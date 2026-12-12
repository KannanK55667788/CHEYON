package com.visteon.connect.data.settings

import android.content.Context
import androidx.datastore.preferences.core.Preferences
import androidx.datastore.preferences.core.booleanPreferencesKey
import androidx.datastore.preferences.core.edit
import androidx.datastore.preferences.core.stringPreferencesKey
import androidx.datastore.preferences.preferencesDataStore
import kotlinx.coroutines.flow.Flow
import kotlinx.coroutines.flow.map

enum class AppMode { DEMO, LIVE }
enum class Units { METRIC, IMPERIAL }

data class AppSettings(
    val onboardingComplete: Boolean = false,
    val mode: AppMode = AppMode.LIVE,
    val vehicleName: String = "Harald V48",
    val profileName: String = "Driver",
    val savedDeviceAddress: String? = null,
    val autoReconnect: Boolean = true,
    val benchTestTransmission: Boolean = false,
    val units: Units = Units.METRIC,
    val alertNotifications: Boolean = true,
)

private val Context.dataStore by preferencesDataStore(name = "visteon_settings")

class SettingsRepository(private val context: Context) {

    private object Keys {
        val onboarding = booleanPreferencesKey("onboarding_complete")
        val mode = stringPreferencesKey("mode")
        val vehicleName = stringPreferencesKey("vehicle_name")
        val profileName = stringPreferencesKey("profile_name")
        val device = stringPreferencesKey("saved_device")
        val autoReconnect = booleanPreferencesKey("auto_reconnect")
        val units = stringPreferencesKey("units")
        val alerts = booleanPreferencesKey("alert_notifications")
    }

    val settings: Flow<AppSettings> = context.dataStore.data.map { p -> p.toSettings() }

    private fun Preferences.toSettings() = AppSettings(
        onboardingComplete = this[Keys.onboarding] ?: false,
        mode = AppMode.LIVE,
        vehicleName = this[Keys.vehicleName] ?: "Harald V48",
        profileName = this[Keys.profileName] ?: "Driver",
        savedDeviceAddress = this[Keys.device],
        autoReconnect = this[Keys.autoReconnect] ?: true,
        // Bench-test transmission is intentionally never persisted: it resets every launch.
        benchTestTransmission = false,
        units = this[Keys.units]?.let { runCatching { Units.valueOf(it) }.getOrNull() } ?: Units.METRIC,
        alertNotifications = this[Keys.alerts] ?: true,
    )

    suspend fun completeOnboarding(mode: AppMode) = context.dataStore.edit {
        it[Keys.onboarding] = true
        it[Keys.mode] = AppMode.LIVE.name
    }

    suspend fun setMode(mode: AppMode) = context.dataStore.edit { it[Keys.mode] = AppMode.LIVE.name }
    suspend fun setVehicleName(name: String) = context.dataStore.edit { it[Keys.vehicleName] = name.take(40) }
    suspend fun setProfileName(name: String) = context.dataStore.edit { it[Keys.profileName] = name.take(40) }
    suspend fun setSavedDevice(address: String?) = context.dataStore.edit {
        if (address == null) it.remove(Keys.device) else it[Keys.device] = address
    }
    suspend fun setAutoReconnect(value: Boolean) = context.dataStore.edit { it[Keys.autoReconnect] = value }
    suspend fun setUnits(units: Units) = context.dataStore.edit { it[Keys.units] = units.name }
    suspend fun setAlertNotifications(value: Boolean) = context.dataStore.edit { it[Keys.alerts] = value }
}
