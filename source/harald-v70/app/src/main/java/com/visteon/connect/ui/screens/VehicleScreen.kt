package com.visteon.connect.ui.screens

import android.os.SystemClock
import android.app.Activity
import android.app.KeyguardManager
import android.content.Context
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.platform.LocalContext
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.outlined.Bluetooth
import androidx.compose.material.icons.outlined.BluetoothDisabled
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.unit.dp
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import com.visteon.connect.AppContainer
import com.visteon.connect.core.ble.BleConnectionSnapshot
import com.visteon.connect.core.ble.BleLinkState
import com.visteon.connect.core.ble.ScannedDevice
import com.visteon.connect.data.settings.AppMode
import com.visteon.connect.data.settings.AppSettings
import com.visteon.connect.data.telemetry.Gear
import com.visteon.connect.data.telemetry.VehicleTelemetry
import com.visteon.connect.ui.components.CircleChip
import com.visteon.connect.ui.components.ConnectionPill
import com.visteon.connect.ui.components.DemoBadge
import com.visteon.connect.ui.components.GlowSlider
import com.visteon.connect.ui.components.PillButton
import com.visteon.connect.ui.components.SectionHeader
import com.visteon.connect.ui.components.SoftCard
import com.visteon.connect.ui.components.TickDial
import com.visteon.connect.ui.components.UNAVAILABLE
import com.visteon.connect.ui.components.orDash
import com.visteon.connect.ui.components.rememberBleActions
import com.visteon.connect.ui.theme.Vc

private const val MAX_SPEED_KMH = 120f

@Composable
fun VehicleScreen(container: AppContainer, settings: AppSettings) {
    val link by container.ble.connection.collectAsStateWithLifecycle()
    val devices by container.ble.scanResults.collectAsStateWithLifecycle()
    val telemetry by container.telemetry.collectAsStateWithLifecycle()
    val actions = rememberBleActions(container)
    val context = LocalContext.current
    var documentsOpen by androidx.compose.runtime.saveable.rememberSaveable { mutableStateOf(false) }
    var pendingDevice by remember { mutableStateOf<ScannedDevice?>(null) }
    var passwordDevice by remember { mutableStateOf<ScannedDevice?>(null) }
    var authError by remember { mutableStateOf<String?>(null) }
    val credential = rememberLauncherForActivityResult(ActivityResultContracts.StartActivityForResult()) { result ->
        val device = pendingDevice
        pendingDevice = null
        if (result.resultCode == Activity.RESULT_OK && device != null) {
            authError = null
            passwordDevice = device
        } else authError = "Authentication cancelled. Vehicle not connected."
    }

    passwordDevice?.let { device ->
        androidx.compose.material3.AlertDialog(
            onDismissRequest = { passwordDevice = null },
            title = { Text("Connect to VISTEON-QNX?") },
            text = { Text("Approve on CHEYON after connecting. BLE is not encrypted; use this isolated prototype only. Phone unlock is local. Device: ${device.address}") },
            confirmButton = { androidx.compose.material3.TextButton(onClick = { container.ble.connectBench(device); passwordDevice = null }) { Text("Connect") } },
            dismissButton = { androidx.compose.material3.TextButton(onClick = { passwordDevice = null }) { Text("Cancel") } },
        )
    }
    LaunchedEffect(Unit) { container.ble.refreshAvailability() }
    androidx.activity.compose.BackHandler(enabled = documentsOpen) { documentsOpen = false }
    if (documentsOpen) {
        Column(Modifier.fillMaxSize().statusBarsPadding().padding(horizontal = 20.dp, vertical = 12.dp)) {
            androidx.compose.material3.TextButton(onClick = { documentsOpen = false }) { Text("Back to Vehicle") }
            VehicleDocuments(container.ble, media = container.videoSound)
        }
        return
    }

    Column(
        Modifier
            .fillMaxSize()
            .statusBarsPadding()
            .verticalScroll(rememberScrollState())
            .padding(horizontal = 20.dp, vertical = 16.dp),
        verticalArrangement = Arrangement.spacedBy(20.dp),
    ) {
        Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.SpaceBetween) {
            Column {
                Text("HARALD", style = MaterialTheme.typography.labelSmall, color = Vc.TextSecondary)
                Text(
                    "Vehicle",
                    style = MaterialTheme.typography.headlineMedium,
                    color = Vc.TextPrimary,
                    modifier = Modifier.semantics { heading() },
                )
            }
            ConnectionPill(state = link.state, isDemo = false)
        }

        PillButton("Vehicle documents", onClick = { documentsOpen = true }, modifier = Modifier.fillMaxWidth())
        DriveCard(telemetry = telemetry, liveReason = container.liveTelemetryUnavailableReason)

        SectionHeader("Connection")
            LinkDetails(link)
            ConnectionActions(
                link = link,
                onScan = actions.scanOrRequestPermission,
                onDisconnect = { container.ble.disconnect() },
            )
            if (actions.permissionDenied) {
                Text("Bluetooth permission is required to find the vehicle.", style = MaterialTheme.typography.bodySmall, color = Vc.Warning)
            }
            DeviceList(
                devices = if (link.state == BleLinkState.CONNECTING || link.state == BleLinkState.DISCOVERING || link.state == BleLinkState.READY) emptyList() else devices.filter { it.isCompatible },
                onConnect = { device ->
                    val manager = context.getSystemService(Context.KEYGUARD_SERVICE) as KeyguardManager
                    @Suppress("DEPRECATION")
                    val intent = manager.createConfirmDeviceCredentialIntent("Unlock Harald", "Authenticate before connecting to the vehicle")
                    if (intent == null || !manager.isDeviceSecure) {
                        authError = "Set a phone screen-lock PIN or password first."
                    } else {
                        pendingDevice = device
                        authError = null
                        credential.launch(intent)
                    }
                },
            )
        authError?.let { Text(it, color = Vc.Warning) }
        Spacer(Modifier.height(8.dp))
    }
}

/** Reference screen 3: tick dial, glow slider and round mode chips. */
@Composable
private fun DriveCard(telemetry: VehicleTelemetry, liveReason: String) {
    val nowMs = SystemClock.elapsedRealtime()
    val updatedAt = telemetry.updatedAtElapsedMs
    SoftCard(Modifier.fillMaxWidth(), padding = 20.dp) {
        Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.SpaceBetween) {
            Column(Modifier.weight(1f)) {
                Text("Drive telemetry", style = MaterialTheme.typography.titleMedium, color = Vc.TextPrimary)
                Text(
                    when {
                        updatedAt == null -> liveReason
                        telemetry.isStale(nowMs) -> "Stale: last update ${(nowMs - updatedAt) / 1000} s ago"
                        else -> "Updated ${(nowMs - updatedAt) / 1000} s ago"
                    },
                    style = MaterialTheme.typography.bodySmall,
                    color = Vc.TextSecondary,
                )
            }
        }

        Column(Modifier.fillMaxWidth().padding(top = 8.dp), horizontalAlignment = Alignment.CenterHorizontally) {
            TickDial(
                fraction = telemetry.speedKmh?.let { (it.toFloat() / MAX_SPEED_KMH) },
                valueText = telemetry.speedKmh.orDash("%.0f"),
                unit = "km/h",
                caption = "Speed",
                startLabel = "0",
                endLabel = "${MAX_SPEED_KMH.toInt()}",
            )
        }

        Row(Modifier.fillMaxWidth().padding(top = 12.dp), horizontalArrangement = Arrangement.SpaceBetween) {
            Text("Throttle", style = MaterialTheme.typography.titleSmall, color = Vc.TextPrimary)
            Text(telemetry.throttlePct.orDash("%.0f%%"), style = MaterialTheme.typography.labelMedium, color = Vc.TextSecondary)
        }
        Spacer(Modifier.height(8.dp))
        GlowSlider(telemetry.throttlePct?.let { (it / 100.0).toFloat() })
        Text("Wheel RPM: ${telemetry.motorRpm ?: "--"}  •  Fuel: ${telemetry.fuelPct.orDash("%.0f%%")}", style = MaterialTheme.typography.bodyMedium)
        Text("Battery ADC: ${telemetry.batteryRawAdc?.let { "$it / 255" } ?: "--"} (bench battery potentiometer)", style = MaterialTheme.typography.bodySmall)
        Text("Battery voltage: ${telemetry.batteryVoltageV.orDash("%.3f V")}  •  Current: ${telemetry.batteryCurrentA.orDash("%.3f A")}", style = MaterialTheme.typography.bodySmall)

        Row(Modifier.fillMaxWidth().padding(top = 22.dp), horizontalArrangement = Arrangement.SpaceBetween) {
            CircleChip("P", "Park", telemetry.gear == Gear.P)
            CircleChip("R", "Reverse", telemetry.gear == Gear.R)
            CircleChip("N", "Neutral", telemetry.gear == Gear.N)
            CircleChip("D", "Drive", telemetry.gear == Gear.D)
        }
        if (telemetry.gear == null) {
            Text(
                "Gear: $UNAVAILABLE (no source)",
                style = MaterialTheme.typography.bodySmall,
                color = Vc.TextDisabled,
                modifier = Modifier.padding(top = 12.dp),
            )
        }
    }
}

@Composable
private fun LinkDetails(link: BleConnectionSnapshot) {
    SoftCard(Modifier.fillMaxWidth()) {
        Text(link.state.label, style = MaterialTheme.typography.titleMedium, color = Vc.TextPrimary)
        Text(
            "Device: ${link.device?.name ?: "none"}",
            style = MaterialTheme.typography.bodySmall,
            color = Vc.TextSecondary,
            modifier = Modifier.padding(top = 6.dp),
        )
        Text(
            "RSSI: ${link.rssi?.let { "$it dBm" } ?: "--"}   MTU: ${link.mtu}",
            style = MaterialTheme.typography.bodySmall,
            color = Vc.TextSecondary,
        )
        if (link.reconnectAttempt > 0) {
            Text("Reconnect attempt ${link.reconnectAttempt}", style = MaterialTheme.typography.bodySmall, color = Vc.Warning)
        }
        link.lastError?.let { Text(it, style = MaterialTheme.typography.bodySmall, color = Vc.Critical) }
    }
}

@Composable
private fun ConnectionActions(link: BleConnectionSnapshot, onScan: () -> Unit, onDisconnect: () -> Unit) {
    val connected = link.state == BleLinkState.READY || link.state == BleLinkState.DISCOVERING
    if (connected) {
        PillButton("Disconnect", onClick = onDisconnect, primary = false, icon = Icons.Outlined.BluetoothDisabled, modifier = Modifier.fillMaxWidth())
    } else {
        PillButton(
            "Find vehicle",
            onClick = onScan,
            icon = Icons.Outlined.Bluetooth,
            enabled = link.state != BleLinkState.BLUETOOTH_OFF && link.state != BleLinkState.UNAVAILABLE,
            modifier = Modifier.fillMaxWidth(),
        )
    }
    if (link.state == BleLinkState.BLUETOOTH_OFF) {
        Text("Turn on Bluetooth, then try again.", style = MaterialTheme.typography.bodySmall, color = Vc.Warning)
    }
    if (link.state == BleLinkState.UNAVAILABLE) {
        Text("This device has no Bluetooth LE support.", style = MaterialTheme.typography.bodySmall, color = Vc.Critical)
    }
}

@Composable
private fun DeviceList(devices: List<ScannedDevice>, onConnect: (ScannedDevice) -> Unit) {
    Column(verticalArrangement = Arrangement.spacedBy(10.dp)) {
        Text("Compatible vehicles", style = MaterialTheme.typography.titleSmall, color = Vc.TextPrimary)
        if (devices.isEmpty()) {
            Text(
                "No VISTEON-QNX server found yet. Disconnect nRF Connect from the Raspberry Pi first.",
                style = MaterialTheme.typography.bodySmall,
                color = Vc.TextSecondary,
            )
        }
        devices.forEach { device ->
            SoftCard(Modifier.fillMaxWidth(), radius = 20.dp, padding = 16.dp) {
                Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.SpaceBetween) {
                    Column(Modifier.weight(1f)) {
                        Text(device.name ?: "VISTEON-QNX", style = MaterialTheme.typography.titleSmall, color = Vc.TextPrimary)
                        Text("${device.address}  ${device.rssi} dBm", style = MaterialTheme.typography.bodySmall, color = Vc.TextSecondary)
                    }
                    PillButton("Connect", onClick = { onConnect(device) })
                }
            }
        }
    }
}

