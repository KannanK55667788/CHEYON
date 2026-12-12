package com.visteon.connect.core.ble

import android.annotation.SuppressLint
import android.bluetooth.BluetoothAdapter
import android.bluetooth.BluetoothDevice
import android.bluetooth.BluetoothGatt
import android.bluetooth.BluetoothGattCallback
import android.bluetooth.BluetoothGattCharacteristic
import android.bluetooth.BluetoothManager
import android.bluetooth.BluetoothProfile
import android.bluetooth.BluetoothStatusCodes
import android.bluetooth.le.ScanCallback
import android.bluetooth.le.ScanFilter
import android.bluetooth.le.ScanResult
import android.bluetooth.le.ScanSettings
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.os.Build
import android.os.ParcelUuid
import android.os.SystemClock
import androidx.core.content.ContextCompat
import com.visteon.connect.core.permissions.AppPermissions
import com.visteon.connect.core.protocol.NavigationPacketEncoder
import com.visteon.connect.core.protocol.VisteonGatt
import com.visteon.connect.core.protocol.toHex
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Job
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.isActive
import kotlinx.coroutines.launch

/** A confirmed GATT session on which navigation packets may be written. */
data class GattSession(val id: Long, val lastAcceptedSequence: UInt?, val startedAtElapsedMs: Long)

interface NavigationPacketSink {
    /** Non-null only while the extended navigation characteristic is verified and ready. */
    val session: StateFlow<GattSession?>
    suspend fun writeNavigation(payload: ByteArray): GattResult
}

/**
 * Native BLE central / GATT client for the VISTEON-QNX peripheral.
 *
 * - Scans with a bounded timeout, filtered by advertised name or service UUID.
 * - Discovers characteristics by UUID (never by ATT handle).
 * - Serialises all GATT operations through [GattOperationQueue].
 * - Uses acknowledged ATT Write Requests (WRITE_TYPE_DEFAULT).
 * - Reconnects with bounded backoff unless the user disconnected explicitly.
 */
@SuppressLint("MissingPermission")
class BleVehicleClient(
    private val context: Context,
    private val scope: CoroutineScope,
    private val diagnostics: DiagnosticsStore,
    private val reconnectPolicy: ReconnectPolicy = ReconnectPolicy(),
) : NavigationPacketSink {

    private val manager = context.getSystemService(BluetoothManager::class.java)
    private val adapter: BluetoothAdapter? get() = manager?.adapter

    private val queue = GattOperationQueue(timeoutMs = 4000L, clock = SystemClock::elapsedRealtime)

    private val _connection = MutableStateFlow(BleConnectionSnapshot())
    val connection: StateFlow<BleConnectionSnapshot> = _connection.asStateFlow()

    private val _scanResults = MutableStateFlow<List<ScannedDevice>>(emptyList())
    val scanResults: StateFlow<List<ScannedDevice>> = _scanResults.asStateFlow()

    private val _session = MutableStateFlow<GattSession?>(null)
    override val session: StateFlow<GattSession?> = _session.asStateFlow()

    @Volatile private var gatt: BluetoothGatt? = null
    @Volatile private var extendedNav: BluetoothGattCharacteristic? = null
    @Volatile private var userRequestedDisconnect = false
    private var sessionCounter = 0L
    private var scanJob: Job? = null
    private var connectTimeoutJob: Job? = null
    private var reconnectJob: Job? = null
    private var rssiJob: Job? = null
    private var setupJob: Job? = null

    var autoReconnectEnabled: Boolean = false

    private val adapterReceiver = object : BroadcastReceiver() {
        override fun onReceive(ctx: Context, intent: Intent) {
            when (intent.getIntExtra(BluetoothAdapter.EXTRA_STATE, BluetoothAdapter.ERROR)) {
                BluetoothAdapter.STATE_OFF, BluetoothAdapter.STATE_TURNING_OFF -> {
                    diagnostics.log(LogLevel.WARN, TAG, "Bluetooth adapter turned off")
                    teardown(BleLinkState.BLUETOOTH_OFF, "Bluetooth was turned off")
                }
                BluetoothAdapter.STATE_ON -> refreshAvailability()
            }
        }
    }

    init {
        ContextCompat.registerReceiver(
            context, adapterReceiver, IntentFilter(BluetoothAdapter.ACTION_STATE_CHANGED), ContextCompat.RECEIVER_NOT_EXPORTED,
        )
        refreshAvailability()
    }

    fun refreshAvailability() {
        val current = _connection.value.state
        val newState = when {
            adapter == null -> BleLinkState.UNAVAILABLE
            !AppPermissions.hasBluetooth(context) -> BleLinkState.PERMISSION_REQUIRED
            adapter?.isEnabled != true -> BleLinkState.BLUETOOTH_OFF
            current in setOf(BleLinkState.UNAVAILABLE, BleLinkState.PERMISSION_REQUIRED, BleLinkState.BLUETOOTH_OFF) -> BleLinkState.DISCONNECTED
            else -> current
        }
        if (newState != current) {
            if (newState in setOf(BleLinkState.PERMISSION_REQUIRED, BleLinkState.BLUETOOTH_OFF) && gatt != null) {
                teardown(newState, newState.label)
            } else {
                _connection.update { it.copy(state = newState) }
            }
        }
    }

    // region Scanning

    fun startScan(timeoutMs: Long = SCAN_TIMEOUT_MS) {
        refreshAvailability()
        val scanner = adapter?.bluetoothLeScanner
        if (_connection.value.state != BleLinkState.DISCONNECTED || scanner == null) {
            diagnostics.log(LogLevel.WARN, TAG, "Scan not started: ${_connection.value.state.label}")
            return
        }
        _scanResults.value = emptyList()
        val filters = listOf(
            ScanFilter.Builder().setDeviceName(VisteonGatt.ADVERTISED_NAME).build(),
            ScanFilter.Builder().setServiceUuid(ParcelUuid(VisteonGatt.SERVICE)).build(),
        )
        val settings = ScanSettings.Builder().setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY).build()
        runCatching { scanner.startScan(filters, settings, scanCallback) }
            .onFailure {
                diagnostics.log(LogLevel.ERROR, TAG, "startScan failed: ${it.message}")
                return
            }
        _connection.update { it.copy(state = BleLinkState.SCANNING, lastError = null) }
        diagnostics.log(LogLevel.INFO, TAG, "Scanning for ${VisteonGatt.ADVERTISED_NAME} (${timeoutMs / 1000}s)")
        scanJob?.cancel()
        scanJob = scope.launch {
            delay(timeoutMs)
            stopScan()
        }
    }

    fun stopScan() {
        scanJob?.cancel()
        runCatching { adapter?.bluetoothLeScanner?.stopScan(scanCallback) }
        if (_connection.value.state == BleLinkState.SCANNING) {
            _connection.update { it.copy(state = BleLinkState.DISCONNECTED) }
            diagnostics.log(LogLevel.INFO, TAG, "Scan finished, ${_scanResults.value.size} compatible device(s)")
        }
    }

    private val scanCallback = object : ScanCallback() {
        override fun onScanResult(callbackType: Int, result: ScanResult) {
            val uuids = result.scanRecord?.serviceUuids.orEmpty()
            val device = ScannedDevice(
                address = result.device.address,
                name = result.scanRecord?.deviceName ?: runCatching { result.device.name }.getOrNull(),
                rssi = result.rssi,
                advertisesVisteonService = uuids.any { it.uuid == VisteonGatt.SERVICE },
                lastSeenElapsedMs = SystemClock.elapsedRealtime(),
            )
            _scanResults.update { list -> (list.filterNot { it.address == device.address } + device).sortedByDescending { it.rssi } }
        }

        override fun onScanFailed(errorCode: Int) {
            diagnostics.log(LogLevel.ERROR, TAG, "Scan failed with code $errorCode")
            _connection.update { it.copy(state = BleLinkState.DISCONNECTED, lastError = "Scan failed ($errorCode)") }
        }
    }

    // endregion

    // region Connection

    private var benchApproved = false

    /** Explicit bench-only connection: V49 does not implement link authentication. */
    fun connectBench(device: ScannedDevice) {
        if (!com.visteon.connect.BuildConfig.DEBUG || device.address.uppercase() !in setOf("FB:58:93:69:25:EE", "FB:58:93:69:25:EF")) {
            _connection.update { it.copy(lastError = "Vehicle connection requires a debug build and the configured device") }
            return
        }
        benchApproved = true
        stopScan()
        userRequestedDisconnect = false
        reconnectJob?.cancel()
        _connection.update { it.copy(device = device, reconnectAttempt = 0, lastError = null) }
        openGatt(device.address, BleLinkState.CONNECTING)
    }

    private fun openGatt(address: String, state: BleLinkState) {
        val bt = adapter
        if (bt == null || !bt.isEnabled || !AppPermissions.hasBluetooth(context)) {
            refreshAvailability()
            return
        }
        closeGatt()
        _connection.update { it.copy(state = state) }
        diagnostics.log(LogLevel.INFO, TAG, "Connecting to $address")
        val remote: BluetoothDevice = bt.getRemoteDevice(address)
        gatt = remote.connectGatt(context, false, gattCallback, BluetoothDevice.TRANSPORT_LE)
        connectTimeoutJob?.cancel()
        connectTimeoutJob = scope.launch {
            delay(CONNECT_TIMEOUT_MS)
            if (_connection.value.state == BleLinkState.CONNECTING || _connection.value.state == BleLinkState.DISCOVERING ||
                _connection.value.state == BleLinkState.RECONNECTING
            ) {
                diagnostics.log(LogLevel.WARN, TAG, "Connection timeout after ${CONNECT_TIMEOUT_MS / 1000}s")
                handleLinkLoss("Connection timeout")
            }
        }
    }

    /** Explicit user disconnect: no automatic reconnection. */
    fun disconnect() {
        userRequestedDisconnect = true
        reconnectJob?.cancel()
        diagnostics.log(LogLevel.INFO, TAG, "User disconnected")
        teardown(BleLinkState.DISCONNECTED, null)
    }

    private fun teardown(state: BleLinkState, error: String?) {
        connectTimeoutJob?.cancel()
        rssiJob?.cancel()
        setupJob?.cancel()
        queue.cancelPending("disconnected")
        _session.value = null
        extendedNav = null
        benchApproved = false
        runCatching { gatt?.disconnect() }
        closeGatt()
        _connection.update {
            it.copy(state = state, rssi = null, services = emptyList(), capabilities = VehicleCapabilities.NONE, lastError = error, simulatedFuelRaw = null)
        }
    }

    private fun closeGatt() {
        runCatching { gatt?.close() }
        gatt = null
    }

    private fun handleLinkLoss(reason: String) {
        val device = _connection.value.device
        teardown(BleLinkState.DISCONNECTED, reason)
        if (userRequestedDisconnect || !autoReconnectEnabled || device == null) return
        val attempt = _connection.value.reconnectAttempt + 1
        val wait = reconnectPolicy.delayFor(attempt)
        if (wait == null) {
            diagnostics.log(LogLevel.ERROR, TAG, "Reconnection abandoned after ${reconnectPolicy.maxAttempts} attempts")
            _connection.update { it.copy(lastError = "Reconnection failed. Tap Connect to retry.", reconnectAttempt = 0) }
            return
        }
        _connection.update { it.copy(state = BleLinkState.RECONNECTING, reconnectAttempt = attempt) }
        diagnostics.log(LogLevel.WARN, TAG, "Reconnect attempt $attempt in ${wait}ms ($reason)")
        reconnectJob?.cancel()
        reconnectJob = scope.launch {
            delay(wait)
            if (!userRequestedDisconnect && autoReconnectEnabled) {
                diagnostics.recordReconnection()
                // Retry only the previously explicitly selected bench vehicle; host approval is still mandatory.
                benchApproved = true
                openGatt(device.address, BleLinkState.RECONNECTING)
            }
        }
    }

    private val gattCallback = object : BluetoothGattCallback() {
        override fun onConnectionStateChange(g: BluetoothGatt, status: Int, newState: Int) {
            if (g != gatt) return
            if (newState == BluetoothProfile.STATE_CONNECTED && status == BluetoothGatt.GATT_SUCCESS) {
                diagnostics.log(LogLevel.INFO, TAG, "Link established, discovering services")
                _connection.update { it.copy(state = BleLinkState.DISCOVERING) }
                setupJob = scope.launch { setUpSession(g) }
            } else {
                val wasReady = _connection.value.state == BleLinkState.READY
                diagnostics.log(LogLevel.WARN, TAG, "Link lost (status=$status, state=$newState)")
                val hint = if (status == 133 && !wasReady) {
                    "Connection refused (133). If nRF Connect is connected to the Raspberry Pi, disconnect it first."
                } else "Connection lost (status $status)"
                scope.launch { if (g == gatt) handleLinkLoss(hint) }
            }
        }

        override fun onServicesDiscovered(g: BluetoothGatt, status: Int) {
            if (g != gatt) return
            queue.complete(status == BluetoothGatt.GATT_SUCCESS, status, expectedName = "discoverServices")
        }

        override fun onCharacteristicWrite(g: BluetoothGatt, characteristic: BluetoothGattCharacteristic, status: Int) {
            if (g != gatt) return
            queue.complete(status == BluetoothGatt.GATT_SUCCESS, status, expectedName = "write " + characteristic.uuid.toString().takeLast(4))
        }

        override fun onCharacteristicRead(g: BluetoothGatt, characteristic: BluetoothGattCharacteristic, value: ByteArray, status: Int) {
            if (g != gatt) return
            queue.complete(status == BluetoothGatt.GATT_SUCCESS, status, value, "read " + characteristic.uuid.toString().takeLast(4))
        }

        @Deprecated("Used below API 33")
        override fun onCharacteristicRead(g: BluetoothGatt, characteristic: BluetoothGattCharacteristic, status: Int) {
            if (g != gatt) return
            @Suppress("DEPRECATION")
            queue.complete(status == BluetoothGatt.GATT_SUCCESS, status, characteristic.value, "read " + characteristic.uuid.toString().takeLast(4))
        }

        override fun onReadRemoteRssi(g: BluetoothGatt, rssi: Int, status: Int) {
            if (g != gatt) return
            if (status == BluetoothGatt.GATT_SUCCESS) _connection.update { it.copy(rssi = rssi) }
            queue.complete(status == BluetoothGatt.GATT_SUCCESS, status, expectedName = "readRemoteRssi")
        }

        override fun onMtuChanged(g: BluetoothGatt, mtu: Int, status: Int) {
            if (status == BluetoothGatt.GATT_SUCCESS) _connection.update { it.copy(mtu = mtu) }
        }
    }

    private suspend fun setUpSession(g: BluetoothGatt) {
        val discovery = queue.execute("discoverServices", onTimeout = { retireTimedOutLink(g) }) { g == gatt && g.discoverServices() }
        if (g != gatt) return
        if (discovery !is GattResult.Success) {
            diagnostics.log(LogLevel.ERROR, TAG, "Service discovery failed: $discovery")
            handleLinkLoss("Service discovery failed")
            return
        }
        val services = g.services.map { s ->
            DiscoveredService(s.uuid, s.characteristics.map { c -> DiscoveredCharacteristic(c.uuid, describeProperties(c.properties)) })
        }
        val visteon = g.getService(VisteonGatt.SERVICE)
        val ext = visteon?.getCharacteristic(VisteonGatt.EXTENDED_NAVIGATION)
        val extWritable = ext != null && (ext.properties and BluetoothGattCharacteristic.PROPERTY_WRITE) != 0
        val capabilities = VehicleCapabilities(
            extendedNavigation = extWritable,
            legacyNavigation = visteon?.getCharacteristic(VisteonGatt.LEGACY_NAVIGATION) != null,
            telemetry = visteon?.getCharacteristic(VisteonGatt.TELEMETRY) != null,
            simulatedFuel = visteon?.getCharacteristic(VisteonGatt.SIMULATED_FUEL) != null,
        )
        _connection.update { it.copy(services = services, capabilities = capabilities, rssi = null) }
        diagnostics.log(LogLevel.INFO, TAG, "Discovered ${services.size} service(s); extended navigation=${capabilities.extendedNavigation}")

        if (!extWritable) {
            diagnostics.log(LogLevel.ERROR, TAG, "Characteristic 5504 missing or not writable. Not a compatible V48 server.")
            teardown(BleLinkState.DISCONNECTED, "Navigation characteristic 5504 not found")
            connectTimeoutJob?.cancel()
            return
        }
        val telem = visteon?.getCharacteristic(VisteonGatt.TELEMETRY)
        if (!benchApproved || telem == null ||
            (telem.properties and BluetoothGattCharacteristic.PROPERTY_READ) == 0 ||
            (telem.properties and (BluetoothGattCharacteristic.PROPERTY_WRITE or BluetoothGattCharacteristic.PROPERTY_WRITE_NO_RESPONSE)) != 0) {
            teardown(BleLinkState.DISCONNECTED, "Expected compatible vehicle profile (read-only 5505)")
            return
        }
        diagnostics.log(LogLevel.WARN, TAG, "Prototype BLE connection is not encrypted; not for road use")
        extendedNav = ext

        // Recover the last accepted sequence through the supported readback of 5504.
        var readback = queue.execute("read 5504", onTimeout = { retireTimedOutLink(g) }) { g == gatt && readCharacteristic(g, ext!!) }
        if (g != gatt) return
        if (readback is GattResult.Rejected && readback.status == 8) {
            connectTimeoutJob?.cancel()
            _connection.update { it.copy(lastError = "Approve the connection on CHEYON (reverse camera has priority)") }
            val deadline=SystemClock.elapsedRealtime()+60000
            while(g==gatt && SystemClock.elapsedRealtime()<deadline && readback is GattResult.Rejected && readback.status==8){
                delay(1000)
                readback=queue.execute("read 5504",onTimeout={retireTimedOutLink(g)}){g==gatt&&readCharacteristic(g,ext!!)}
            }
            if(g!=gatt)return
            if(readback !is GattResult.Success){teardown(BleLinkState.DISCONNECTED,"Connection not approved on CHEYON");return}
        }
        val lastAccepted = (readback as? GattResult.Success)?.value?.let(NavigationPacketEncoder::decode)?.sequence
        diagnostics.log(
            LogLevel.INFO, TAG,
            if (lastAccepted != null) "Readback sequence=$lastAccepted; continuing above it" else "No valid readback; new session starts at 1",
        )

        capabilities.takeIf { it.simulatedFuel }?.let {
            val fuel = queue.execute("read 5503", onTimeout = { retireTimedOutLink(g) }) { g == gatt && readCharacteristic(g, visteon!!.getCharacteristic(VisteonGatt.SIMULATED_FUEL)) }
            val raw = (fuel as? GattResult.Success)?.value?.toHex()
            _connection.update { it.copy(simulatedFuelRaw = raw) }
        }

        if (g != gatt) return
        connectTimeoutJob?.cancel()
        sessionCounter += 1
        _session.value = GattSession(sessionCounter, lastAccepted, SystemClock.elapsedRealtime())
        _connection.update { it.copy(state = BleLinkState.READY, reconnectAttempt = 0, lastError = null) }
        diagnostics.log(LogLevel.INFO, TAG, "Session $sessionCounter ready")
        startRssiPolling(g)
    }

    private fun retireTimedOutLink(g: BluetoothGatt) {
        if (g == gatt) handleLinkLoss("GATT timeout — reconnect required")
    }

    private fun readCharacteristic(g: BluetoothGatt, c: BluetoothGattCharacteristic): Boolean = g.readCharacteristic(c)

    private fun startRssiPolling(g: BluetoothGatt) {
        rssiJob?.cancel()
        rssiJob = scope.launch {
            while (isActive && _connection.value.state == BleLinkState.READY) {
                queue.execute("readRemoteRssi", onTimeout = { retireTimedOutLink(g) }) { g == gatt && g.readRemoteRssi() }
                delay(RSSI_INTERVAL_MS)
            }
        }
    }

    override suspend fun writeNavigation(payload: ByteArray): GattResult {
        val g = gatt
        val c = extendedNav
        if (g == null || c == null || _session.value == null) return GattResult.StartFailed("not connected")
        require(payload.size <= VisteonGatt.MAX_PAYLOAD_AT_DEFAULT_MTU) { "Payload exceeds default ATT MTU" }
        return queue.execute("write 5504", onTimeout = { retireTimedOutLink(g) }) {
            if (g != gatt) return@execute false
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
                g.writeCharacteristic(c, payload, BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT) == BluetoothStatusCodes.SUCCESS
            } else {
                @Suppress("DEPRECATION")
                c.writeType = BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT
                @Suppress("DEPRECATION")
                c.value = payload
                @Suppress("DEPRECATION")
                g.writeCharacteristic(c)
            }
        }
    }

    suspend fun writeCompanion(payload: ByteArray): GattResult {
        val g = gatt ?: return GattResult.StartFailed("not connected")
        if (_session.value == null) return GattResult.StartFailed("not ready")
        val c = g.getService(VisteonGatt.SERVICE)?.getCharacteristic(java.util.UUID.fromString("f0debc9a-7856-4abc-9234-112233445509")) ?: return GattResult.StartFailed("no companion characteristic")
        require(payload.size == 20)
        return queue.execute("write 5509", onTimeout = { retireTimedOutLink(g) }) {
            if (g != gatt) return@execute false
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) g.writeCharacteristic(c, payload, BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT) == BluetoothStatusCodes.SUCCESS
            else {
                @Suppress("DEPRECATION")
                c.writeType = BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT
                @Suppress("DEPRECATION")
                c.value = payload
                @Suppress("DEPRECATION")
                g.writeCharacteristic(c)
            }
        }
    }
    fun hasCompanion(): Boolean = _session.value != null && gatt?.getService(VisteonGatt.SERVICE)?.getCharacteristic(java.util.UUID.fromString("f0debc9a-7856-4abc-9234-112233445509")) != null

    suspend fun readMediaCommand(): ByteArray? {
        val g=gatt ?: return null
        if (_session.value==null) return null
        val c=g.getService(VisteonGatt.SERVICE)?.getCharacteristic(java.util.UUID.fromString("f0debc9a-7856-4abc-9234-11223344550a")) ?: return null
        val result=queue.execute("read 550a", onTimeout={retireTimedOutLink(g)}) { g==gatt && g.readCharacteristic(c) }
        return (result as? GattResult.Success)?.value
    }
    // New 550D: approved session only, IPv4 address and fixed TCP port. No token over BLE.
    suspend fun readVoiceEndpoint(): String? {
        val g=gatt ?: return null
        val session=_session.value?.id ?: return null
        val c=g.getService(VisteonGatt.SERVICE)?.getCharacteristic(java.util.UUID.fromString("f0debc9a-7856-4abc-9234-11223344550d")) ?: return null
        val r=queue.execute("read 550d", onTimeout={retireTimedOutLink(g)}) { g==gatt && g.readCharacteristic(c) }
        val b=(r as? GattResult.Success)?.value ?: return null
        if(g!=gatt || _session.value?.id!=session || b.size!=7 || b[0].toInt()!=1)return null
        val port=(b[5].toInt() and 255) or ((b[6].toInt() and 255) shl 8)
        if(port!=8095)return null
        val octets=(1..4).map{b[it].toInt() and 255}
        if(octets[0]==0 || octets[0]>=224 || octets[0]==127)return null
        return octets.joinToString(".")
    }
    suspend fun readVoiceQuery(): ByteArray? {
        val g=gatt ?: return null
        if (_session.value==null) return null
        val c=g.getService(VisteonGatt.SERVICE)?.getCharacteristic(java.util.UUID.fromString("f0debc9a-7856-4abc-9234-11223344550c")) ?: return null
        val result=queue.execute("read 550c", onTimeout={retireTimedOutLink(g)}) { g==gatt && g.readCharacteristic(c) }
        return (result as? GattResult.Success)?.value
    }
    fun hasDocumentUpload(): Boolean = _session.value != null && gatt?.getService(VisteonGatt.SERVICE)?.getCharacteristic(java.util.UUID.fromString("f0debc9a-7856-4abc-9234-11223344550b")) != null
    suspend fun readDocumentStatus(): ByteArray? {
        val g=gatt ?: return null
        if (_session.value==null) return null
        val c=g.getService(VisteonGatt.SERVICE)?.getCharacteristic(java.util.UUID.fromString("f0debc9a-7856-4abc-9234-11223344550b")) ?: return null
        val result=queue.execute("read 550b", onTimeout={retireTimedOutLink(g)}) { g==gatt && g.readCharacteristic(c) }
        return (result as? GattResult.Success)?.value
    }
    suspend fun readTelemetry(): ByteArray? {
        val g = gatt ?: return null
        if (_session.value == null) return null
        val c = g.getService(VisteonGatt.SERVICE)?.getCharacteristic(VisteonGatt.TELEMETRY) ?: return null
        val result = queue.execute("read 5505", onTimeout = { retireTimedOutLink(g) }) { g == gatt && g.readCharacteristic(c) }
        return (result as? GattResult.Success)?.value
    }
    // endregion

    private fun describeProperties(p: Int): List<String> = buildList {
        if (p and BluetoothGattCharacteristic.PROPERTY_READ != 0) add("Read")
        if (p and BluetoothGattCharacteristic.PROPERTY_WRITE != 0) add("Write")
        if (p and BluetoothGattCharacteristic.PROPERTY_WRITE_NO_RESPONSE != 0) add("WriteNoResp")
        if (p and BluetoothGattCharacteristic.PROPERTY_NOTIFY != 0) add("Notify")
        if (p and BluetoothGattCharacteristic.PROPERTY_INDICATE != 0) add("Indicate")
    }

    companion object {
        private const val TAG = "BLE"
        const val SCAN_TIMEOUT_MS = 12_000L
        const val CONNECT_TIMEOUT_MS = 15_000L
        const val RSSI_INTERVAL_MS = 3_000L
    }
}
