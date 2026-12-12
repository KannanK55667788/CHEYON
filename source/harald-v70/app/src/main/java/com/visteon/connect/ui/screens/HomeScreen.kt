package com.visteon.connect.ui.screens

import android.os.SystemClock
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.aspectRatio
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.outlined.Bluetooth
import androidx.compose.material.icons.outlined.BluetoothConnected
import androidx.compose.material.icons.outlined.BluetoothSearching
import androidx.compose.material.icons.outlined.BatteryChargingFull
import androidx.compose.material.icons.outlined.LocalGasStation
import androidx.compose.material.icons.outlined.Settings
import androidx.compose.material.icons.outlined.Person
import androidx.compose.material.icons.outlined.Speed
import androidx.compose.material.icons.outlined.Stop
import androidx.compose.material.icons.outlined.Navigation
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.SpanStyle
import androidx.compose.ui.text.buildAnnotatedString
import androidx.compose.ui.text.withStyle
import androidx.compose.ui.unit.dp
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import com.visteon.connect.AppContainer
import com.visteon.connect.R
import com.visteon.connect.core.ble.BleLinkState
import com.visteon.connect.data.settings.AppMode
import com.visteon.connect.data.settings.AppSettings
import com.visteon.connect.domain.model.formatDistance
import com.visteon.connect.ui.MainTab
import com.visteon.connect.ui.components.DarkRoundButton
import com.visteon.connect.ui.components.GlowButton
import com.visteon.connect.ui.components.InsightTile
import com.visteon.connect.ui.components.ManeuverArrow
import com.visteon.connect.ui.components.SectionHeader
import com.visteon.connect.ui.components.SoftCard
import com.visteon.connect.ui.components.StatusItem
import com.visteon.connect.ui.components.UNAVAILABLE
import com.visteon.connect.ui.components.orDash
import com.visteon.connect.ui.components.rememberBleActions
import com.visteon.connect.ui.theme.Vc
import kotlinx.coroutines.launch

@Composable
fun HomeScreen(container: AppContainer, settings: AppSettings, onNavigate: (MainTab) -> Unit) {
    val telemetry by container.telemetry.collectAsStateWithLifecycle()
    val link by container.ble.connection.collectAsStateWithLifecycle()
    val nav by container.activeSnapshot.collectAsStateWithLifecycle()
    val locationPermission = androidx.activity.compose.rememberLauncherForActivityResult(androidx.activity.result.contract.ActivityResultContracts.RequestMultiplePermissions()) { container.navigation.startLocation() }
    val weather by container.navigation.weather.collectAsStateWithLifecycle()
    val nowMs = SystemClock.elapsedRealtime()
    val actions = rememberBleActions(container)

    val connected = link.state == BleLinkState.READY
    val busy = link.state == BleLinkState.SCANNING || link.state == BleLinkState.CONNECTING ||
        link.state == BleLinkState.DISCOVERING || link.state == BleLinkState.RECONNECTING

    Column(
        Modifier
            .fillMaxSize()
            .statusBarsPadding()
            .verticalScroll(rememberScrollState())
            .padding(horizontal = 20.dp),
    ) {
        // Top bar
        Row(
            Modifier.fillMaxWidth().padding(top = 12.dp),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.SpaceBetween,
        ) {
            androidx.compose.material3.TextButton(onClick = { onNavigate(MainTab.VEHICLE) }) { Text("Vehicle") }
            val context = androidx.compose.ui.platform.LocalContext.current
            androidx.compose.material3.TextButton(onClick = {
                (context as? com.visteon.connect.MainActivity)?.openCheyonVoice()
            }) { Text("CHEYON Voice") }
            androidx.compose.material3.IconButton(onClick = { onNavigate(MainTab.SETTINGS) }) { Icon(Icons.Outlined.Settings, contentDescription = "Settings", tint = Vc.TextPrimary) }
        }

        if (weather == null) androidx.compose.material3.TextButton(onClick = { locationPermission.launch(com.visteon.connect.core.permissions.AppPermissions.location) }) { Text("Enable GPS for weather") }
        weather?.takeIf { System.currentTimeMillis()/1000 - it.epoch < 1800 }?.let { w ->
            Text("Weather · %.1f°C · %d%% humidity · %.1f km/h wind".format(w.temp,w.humidity,w.wind), color=Vc.TextSecondary, modifier=Modifier.padding(top=12.dp))
        }
        // Hero title
        Column(Modifier.fillMaxWidth().padding(top = 8.dp), horizontalAlignment = Alignment.CenterHorizontally) {
            Text("HARALD", style = MaterialTheme.typography.labelSmall, color = Vc.TextSecondary)
            Text(
                settings.vehicleName,
                style = MaterialTheme.typography.headlineLarge,
                color = Vc.TextPrimary,
                modifier = Modifier.semantics { heading() },
            )
        }

        // Big number: battery charge, with the car underneath.
        Row(Modifier.fillMaxWidth().padding(top = 20.dp), horizontalArrangement = Arrangement.Center, verticalAlignment = Alignment.Top) {
            Text(
                telemetry.batterySocPct.orDash("%.0f"),
                style = MaterialTheme.typography.displayLarge,
                color = if (telemetry.batterySocPct == null) Vc.TextDisabled else Vc.TextPrimary,
            )
            if (telemetry.batterySocPct != null) {
                Text("%", style = MaterialTheme.typography.titleMedium, color = Vc.TextSecondary, modifier = Modifier.padding(top = 18.dp, start = 4.dp))
            }
        }
        Text(
            "Battery level (pot)",
            style = MaterialTheme.typography.labelMedium,
            color = Vc.TextSecondary,
            modifier = Modifier.fillMaxWidth(),
            textAlign = androidx.compose.ui.text.style.TextAlign.Center,
        )

        Box(Modifier.fillMaxWidth().padding(top = 4.dp)) {
            Image(
                painterResource(R.drawable.car_side),
                contentDescription = "Vehicle",
                modifier = Modifier.fillMaxWidth().aspectRatio(1280f / 714f),
                contentScale = ContentScale.Fit,
            )
            // Fade the photo's bottom edge into the page background.
            Box(
                Modifier
                    .fillMaxWidth()
                    .aspectRatio(1280f / 714f)
                    .background(Brush.verticalGradient(0.7f to androidx.compose.ui.graphics.Color.Transparent, 1f to Vc.Background)),
            )
        }

        // Status line + big glowing button
        val (word, wordColor) = when {
            connected -> "CONNECTED" to Vc.Accent
            busy -> "LINKING" to Vc.Accent
            else -> "OFFLINE" to Vc.TextSecondary
        }
        Text(
            buildAnnotatedString {
                append("Vehicle is ")
                withStyle(SpanStyle(color = wordColor)) { append(word) }
            },
            style = MaterialTheme.typography.titleMedium,
            color = Vc.TextPrimary,
            modifier = Modifier.fillMaxWidth(),
            textAlign = androidx.compose.ui.text.style.TextAlign.Center,
        )
        Column(Modifier.fillMaxWidth().padding(top = 20.dp), horizontalAlignment = Alignment.CenterHorizontally) {
            GlowButton(
                icon = when {
                    connected -> Icons.Outlined.BluetoothConnected
                    busy -> Icons.Outlined.BluetoothSearching
                    else -> Icons.Outlined.Bluetooth
                },
                contentDescription = when {
                    connected -> "Disconnect from vehicle"
                    else -> "Find vehicle"
                },
                size = 84.dp,
                enabled = !busy,
                onClick = {
                    when {
                        connected -> container.ble.disconnect()
                        else -> {
                            actions.scanOrRequestPermission()
                            onNavigate(MainTab.VEHICLE)
                        }
                    }
                },
            )
            Text(
                when {
                    connected -> "Tap to disconnect"
                    busy -> link.state.label
                    else -> "Tap to find vehicle"
                },
                style = MaterialTheme.typography.labelMedium,
                color = Vc.TextPrimary,
                modifier = Modifier.padding(top = 12.dp),
            )
        }

        if (telemetry.updatedAtElapsedMs == null) {
            Text(
                container.liveTelemetryUnavailableReason,
                style = MaterialTheme.typography.bodySmall,
                color = Vc.TextSecondary,
                modifier = Modifier.fillMaxWidth().padding(top = 16.dp),
                textAlign = androidx.compose.ui.text.style.TextAlign.Center,
            )
        }

        // Status
        Spacer(Modifier.height(32.dp))
        SectionHeader("Status")
        Spacer(Modifier.height(14.dp))
        Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(12.dp)) {
            StatusItem(Icons.Outlined.BatteryChargingFull, Vc.Success, "Battery (pot)", telemetry.batterySocPct.orDash("%.0f%%"), Modifier.weight(1f))
            StatusItem(Icons.Outlined.Speed, Vc.Accent, "Speed", telemetry.speedKmh.orDash("%.0f km/h"), Modifier.weight(1f))
            StatusItem(Icons.Outlined.LocalGasStation, Vc.Critical, "Fuel", telemetry.fuelPct.orDash("%.0f%%"), Modifier.weight(1f))
        }

        // Navigation
        Spacer(Modifier.height(28.dp))
        SectionHeader("Navigation", trailing = "Open", onTrailingClick = { onNavigate(MainTab.NAVIGATE) })
        Spacer(Modifier.height(14.dp))
        val snapshot = nav
        SoftCard(Modifier.fillMaxWidth(), onClick = { onNavigate(MainTab.NAVIGATE) }) {
            Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(14.dp)) {
                if (snapshot != null) {
                    ManeuverArrow(snapshot.providerManeuver, size = 56.dp)
                }
                Column(Modifier.weight(1f)) {
                    Text(
                        if (snapshot != null) snapshot.instruction else "No active route",
                        style = MaterialTheme.typography.titleMedium,
                        color = Vc.TextPrimary,
                    )
                    Text(
                        if (snapshot != null) "In ${formatDistance(snapshot.distanceToNextTurnM)}" else "Open Navigate to start guidance for the cluster.",
                        style = MaterialTheme.typography.bodySmall,
                        color = Vc.TextSecondary,
                    )
                }
                if (snapshot != null) {
                    GlowButton(Icons.Outlined.Stop, "Stop navigation", onClick = { container.stopNavigation() }, size = 52.dp)
                } else {
                    GlowButton(Icons.Outlined.Navigation, "Open navigation", onClick = { onNavigate(MainTab.NAVIGATE) }, size = 52.dp)
                }
            }
        }
        Spacer(Modifier.height(24.dp))
    }
}
