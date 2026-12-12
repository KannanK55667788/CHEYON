package com.visteon.connect.data.telemetry

import com.visteon.connect.core.ble.BleConnectionSnapshot
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.map
import kotlinx.coroutines.flow.stateIn
import kotlinx.coroutines.flow.SharingStarted
import kotlinx.coroutines.isActive
import kotlinx.coroutines.launch
import kotlin.math.PI
import kotlin.math.sin

data class TelemetrySample(val elapsedMs: Long, val voltage: Double?, val current: Double?, val powerKw: Double?)

interface VehicleTelemetryProvider {
    val telemetry: StateFlow<VehicleTelemetry>
    val history: StateFlow<List<TelemetrySample>>
    /** Human explanation shown when values are unavailable. */
    val unavailableReason: String?
}

/** Clearly labelled DEMO data. Never used in Live Vehicle Mode. */
class DemoVehicleTelemetryProvider(scope: CoroutineScope, private val clock: () -> Long) : VehicleTelemetryProvider {
    private val _telemetry = MutableStateFlow(VehicleTelemetry(isDemo = true))
    override val telemetry: StateFlow<VehicleTelemetry> = _telemetry.asStateFlow()
    private val _history = MutableStateFlow<List<TelemetrySample>>(emptyList())
    override val history: StateFlow<List<TelemetrySample>> = _history.asStateFlow()
    override val unavailableReason: String? = null

    init {
        scope.launch {
            var t = 0.0
            var trip = 12.4
            var soc = 78.0
            while (isActive) {
                val speed = 42 + 18 * sin(t / 9.0)
                val current = 38 + 22 * sin(t / 6.0 + PI / 3)
                val voltage = 352.0 - current * 0.08
                trip += speed / 3600.0
                soc = (soc - 0.002).coerceAtLeast(5.0)
                val now = clock()
                _telemetry.value = VehicleTelemetry(
                    speedKmh = speed,
                    motorRpm = (speed * 92).toInt(),
                    gear = Gear.D,
                    batterySocPct = soc,
                    fuelPct = null,
                    batteryVoltageV = voltage,
                    batteryCurrentA = current,
                    odometerKm = 18_240.0 + trip,
                    tripKm = trip,
                    throttlePct = (speed / 1.2).coerceIn(0.0, 100.0),
                    motorOk = true,
                    reverseCameraOk = true,
                    sensorsValid = true,
                    updatedAtElapsedMs = now,
                    isDemo = true,
                )
                _history.value = (_history.value + TelemetrySample(now, voltage, current, voltage * current / 1000)).takeLast(60)
                t += 1
                delay(1_000)
            }
        }
    }
}

/** Live V49 read-only telemetry; each validity bit is independent. */
class BleVehicleTelemetryProvider(scope: CoroutineScope, private val ble: com.visteon.connect.core.ble.BleVehicleClient) : VehicleTelemetryProvider {
    private val values = MutableStateFlow(VehicleTelemetry.UNAVAILABLE)
    override val telemetry: StateFlow<VehicleTelemetry> = values.asStateFlow()
    private val samples = MutableStateFlow<List<TelemetrySample>>(emptyList())
    override val history: StateFlow<List<TelemetrySample>> = samples.asStateFlow()
    override val unavailableReason = "Waiting for genuine vehicle telemetry (GATT 5505)"
    init {
        scope.launch { ble.connection.collect { if (!it.state.isConnected) { values.value = VehicleTelemetry.UNAVAILABLE; samples.value = emptyList() } } }
        scope.launch { while(isActive) {
            val session = ble.session.value?.id
            val raw = if (session != null && ble.connection.value.capabilities.telemetry) ble.readTelemetry() else null
            val next = if (session != null && session == ble.session.value?.id && ble.connection.value.state.isConnected)
                decodeV49(raw, android.os.SystemClock.elapsedRealtime()) else null
            values.value = next ?: VehicleTelemetry.UNAVAILABLE
            if(next != null) samples.value = (samples.value + TelemetrySample(next.updatedAtElapsedMs!!,next.batteryVoltageV,next.batteryCurrentA,next.powerKw)).takeLast(60)
            delay(1000)
        } }
    }
}

