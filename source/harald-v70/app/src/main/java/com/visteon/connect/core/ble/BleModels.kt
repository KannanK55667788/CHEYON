package com.visteon.connect.core.ble

import java.util.UUID

enum class BleLinkState(val label: String) {
    UNAVAILABLE("Bluetooth unavailable"),
    BLUETOOTH_OFF("Bluetooth off"),
    PERMISSION_REQUIRED("Permission required"),
    DISCONNECTED("Disconnected"),
    SCANNING("Scanning"),
    CONNECTING("Connecting"),
    DISCOVERING("Discovering services"),
    READY("Ready"),
    RECONNECTING("Reconnecting"),
    ;

    val isConnected: Boolean get() = this == READY
}

/** Outcome of the most recent navigation write, distinct from the link state. */
enum class WriteStatus(val label: String) {
    IDLE("Idle"),
    SENDING("Sending"),
    ACKNOWLEDGED("GATT acknowledged"),
    REJECTED("GATT rejected"),
    TIMEOUT("Write timeout"),
}

data class ScannedDevice(
    val address: String,
    val name: String?,
    val rssi: Int,
    val advertisesVisteonService: Boolean,
    val lastSeenElapsedMs: Long,
) {
    val isCompatible: Boolean get() = advertisesVisteonService || name == com.visteon.connect.core.protocol.VisteonGatt.ADVERTISED_NAME
}

data class DiscoveredCharacteristic(val uuid: UUID, val properties: List<String>)
data class DiscoveredService(val uuid: UUID, val characteristics: List<DiscoveredCharacteristic>)

/** Capabilities are derived only from what the connected server actually exposes. */
data class VehicleCapabilities(
    val extendedNavigation: Boolean = false,
    val legacyNavigation: Boolean = false,
    val simulatedFuel: Boolean = false,
    val telemetry: Boolean = false,
    val vehicleMedia: Boolean = false,
    val secureSession: Boolean = false,
) {
    companion object {
        val NONE = VehicleCapabilities()
    }
}

data class BleConnectionSnapshot(
    val state: BleLinkState = BleLinkState.DISCONNECTED,
    val device: ScannedDevice? = null,
    val rssi: Int? = null,
    val services: List<DiscoveredService> = emptyList(),
    val capabilities: VehicleCapabilities = VehicleCapabilities.NONE,
    val mtu: Int = 23,
    val reconnectAttempt: Int = 0,
    val lastError: String? = null,
    val simulatedFuelRaw: String? = null,
)

/** Bounded exponential backoff for automatic reconnection. */
class ReconnectPolicy(
    private val baseDelayMs: Long = 1_000,
    private val maxDelayMs: Long = 30_000,
    val maxAttempts: Int = 8,
) {
    fun delayFor(attempt: Int): Long? {
        if (attempt < 1 || attempt > maxAttempts) return null
        val exp = baseDelayMs shl (attempt - 1).coerceAtMost(16)
        return exp.coerceAtMost(maxDelayMs)
    }
}
