package com.visteon.connect.ui.screens

import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.OutlinedTextFieldDefaults
import androidx.compose.material3.Switch
import androidx.compose.material3.SwitchDefaults
import androidx.compose.material3.Text
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.unit.dp
import com.visteon.connect.AppContainer
import com.visteon.connect.data.settings.AppMode
import com.visteon.connect.data.settings.AppSettings
import com.visteon.connect.ui.components.CircleChip
import com.visteon.connect.ui.components.PillButton
import com.visteon.connect.ui.components.SectionHeader
import com.visteon.connect.ui.components.SoftCard
import com.visteon.connect.ui.theme.Vc
import kotlinx.coroutines.launch

@Composable
fun SettingsScreen(container: AppContainer, settings: AppSettings) {
    val scope = rememberCoroutineScope()
    val repository = container.settingsRepository
    var vehicleName by remember(settings.vehicleName) { mutableStateOf(settings.vehicleName) }
    var profileName by remember(settings.profileName) { mutableStateOf(settings.profileName) }
    val dirty = vehicleName.trim() != settings.vehicleName || profileName.trim() != settings.profileName

    Column(
        Modifier
            .fillMaxSize()
            .statusBarsPadding()
            .verticalScroll(rememberScrollState())
            .padding(horizontal = 20.dp, vertical = 16.dp),
        verticalArrangement = Arrangement.spacedBy(20.dp),
    ) {
        Column {
            Text("HARALD", style = MaterialTheme.typography.labelSmall, color = Vc.TextSecondary)
            Text(
                "Settings",
                style = MaterialTheme.typography.headlineMedium,
                color = Vc.TextPrimary,
                modifier = Modifier.semantics { heading() },
            )
        }

        SoftCard(Modifier.fillMaxWidth()) {
            Text("Names", style = MaterialTheme.typography.titleSmall, color = Vc.TextPrimary)
            Column(Modifier.padding(top = 12.dp), verticalArrangement = Arrangement.spacedBy(12.dp)) {
                NameField("Your name", profileName) { profileName = it.take(40) }
                NameField("Vehicle name", vehicleName) { vehicleName = it.take(40) }
                PillButton(
                    "Save",
                    onClick = {
                        scope.launch {
                            repository.setProfileName(profileName.trim().ifBlank { "Driver" })
                            repository.setVehicleName(vehicleName.trim().ifBlank { "Harald V48" })
                        }
                    },
                    enabled = dirty,
                    modifier = Modifier.fillMaxWidth(),
                )
            }
        }

        SectionHeader("Preferences")
        SettingSwitch(
            title = "Reconnect automatically",
            body = "Retry with bounded backoff after the vehicle link is lost.",
            checked = settings.autoReconnect,
            onCheckedChange = { value -> scope.launch { repository.setAutoReconnect(value) } },
        )
        SettingSwitch(
            title = "Alert notifications",
            body = "Show vehicle alert summaries on the home dashboard.",
            checked = settings.alertNotifications,
            onCheckedChange = { value -> scope.launch { repository.setAlertNotifications(value) } },
        )

        VoiceConnectionSettings()
        val videoStatus by container.videoSound.message.collectAsStateWithLifecycle()
        SectionHeader("CHEYON video sound · V70")
        SoftCard(Modifier.fillMaxWidth()) {
            Text(videoStatus)
            Text("Connect the Bluetooth speaker with media audio enabled. Select the speaker in Android media output. Video sound uses verified local tracks when bundled, or Wi-Fi cache otherwise. Hands-free listening pauses during music, video and navigation.",style=MaterialTheme.typography.bodySmall)
        }

        Text(
            "Harald V70 · VisteonConnect",
            style = MaterialTheme.typography.labelMedium,
            color = Vc.TextDisabled,
            modifier = Modifier.fillMaxWidth(),
        )
    }
}

@Composable
private fun NameField(label: String, value: String, onChange: (String) -> Unit) {
    OutlinedTextField(
        value = value,
        onValueChange = onChange,
        label = { Text(label) },
        singleLine = true,
        modifier = Modifier.fillMaxWidth(),
        shape = MaterialTheme.shapes.medium,
        colors = OutlinedTextFieldDefaults.colors(
            focusedBorderColor = Vc.Accent,
            unfocusedBorderColor = Vc.Divider,
            focusedLabelColor = Vc.Accent,
            unfocusedLabelColor = Vc.TextSecondary,
            cursorColor = Vc.Accent,
            focusedTextColor = Vc.TextPrimary,
            unfocusedTextColor = Vc.TextPrimary,
        ),
    )
}

@Composable
private fun SettingSwitch(title: String, body: String, checked: Boolean, onCheckedChange: (Boolean) -> Unit) {
    SoftCard(Modifier.fillMaxWidth(), radius = 22.dp, padding = 16.dp) {
        Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.SpaceBetween) {
            Column(Modifier.weight(1f).padding(end = 12.dp)) {
                Text(title, style = MaterialTheme.typography.titleSmall, color = Vc.TextPrimary)
                Text(body, style = MaterialTheme.typography.bodySmall, color = Vc.TextSecondary)
            }
            Switch(
                checked = checked,
                onCheckedChange = onCheckedChange,
                colors = SwitchDefaults.colors(
                    checkedThumbColor = Vc.OnAccent,
                    checkedTrackColor = Vc.Accent,
                    uncheckedThumbColor = Vc.TextSecondary,
                    uncheckedTrackColor = Vc.Elevated,
                ),
            )
        }
    }
}


@Composable
private fun VoiceConnectionSettings() {
    val context = androidx.compose.ui.platform.LocalContext.current
    val prefs = remember { com.visteon.connect.VoiceBridgeSettings.prefs(context) }
    var host by remember { mutableStateOf(prefs.getString("host", "") ?: "") }
    var key by remember { mutableStateOf(prefs.getString("token", "") ?: "") }
    var message by remember { mutableStateOf("") }
    SectionHeader("CHEYON voice connection")
    SoftCard(Modifier.fillMaxWidth()) {
        Text("One-time setup. HARALD forwards Bluetooth microphone audio to the Pi and plays its response. AI runs only on the Pi.", color=Vc.TextSecondary)
        OutlinedTextField(value=host,onValueChange={host=it.take(15);message=""},label={Text("Pi Wi-Fi IPv4 (optional manual fallback)")},singleLine=true,modifier=Modifier.fillMaxWidth())
        OutlinedTextField(value=key,onValueChange={key=it.take(32);message=""},label={Text("Local voice token")},singleLine=true,visualTransformation=androidx.compose.ui.text.input.PasswordVisualTransformation(),modifier=Modifier.fillMaxWidth())
        PillButton("Save voice connection",onClick={
            if(com.visteon.connect.VoiceBridgeSettings.tokenValid(key.trim()) && (host.isBlank() || com.visteon.connect.VoiceBridgeSettings.valid(host.trim(),key.trim()))) {
                prefs.edit().putString("host",host.trim()).putString("token",key.trim()).apply();message="Saved. Approved BLE supplies IP automatically on V57. Enable hands-free once from CHEYON Voice."
            } else message="Enter the Pi Wi-Fi IPv4 (optional manual fallback) and 32-character lowercase hexadecimal token."
        },modifier=Modifier.fillMaxWidth())
        androidx.compose.material3.TextButton(onClick={prefs.edit().clear().apply();host="";key="";message="Connection cleared."}){Text("Clear voice connection")}
        if(message.isNotBlank())Text(message,color=Vc.TextPrimary)
        Text("Use a private hotspot. Token stored in app-private preferences; this prototype connection is not encrypted.",style=MaterialTheme.typography.bodySmall,color=Vc.TextSecondary)
    }
}
