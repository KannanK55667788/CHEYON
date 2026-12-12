package com.visteon.connect.domain.model

import com.visteon.connect.core.protocol.Maneuver
import com.visteon.connect.core.protocol.ManeuverMapper
import com.visteon.connect.core.protocol.NavigationState
import com.visteon.connect.core.protocol.ProviderManeuver

enum class NavigationSource { SIMULATOR, GOOGLE_NAVIGATION, VALHALLA, WHEEL_BENCH }

/** The most recent guidance from a navigation provider. Only the latest one is ever kept. */
data class NavigationSnapshot(
    val state: NavigationState,
    val providerManeuver: ProviderManeuver,
    val distanceToNextTurnM: Long,
    val remainingDistanceM: Long,
    val remainingTimeS: Long,
    val instruction: String,
    val currentRoad: String? = null,
    val nextRoad: String? = null,
    val capturedAtElapsedMs: Long,
    val source: NavigationSource,
    val nextTurnIndex: Int = -1,
) {
    /** Maneuver that will be transmitted; NONE when the mapping would be misleading. */
    val transmittedManeuver: Maneuver get() = ManeuverMapper.toV48OrNone(providerManeuver)
    val isAmbiguousForVehicle: Boolean get() = ManeuverMapper.toV48(providerManeuver) == null
}

sealed interface ProviderAvailability {
    data object Available : ProviderAvailability
    data class Unavailable(val reason: String, val steps: List<String>) : ProviderAvailability
}

fun formatDistance(meters: Long): String = when {
    meters < 0 -> "--"
    meters < 1000 -> "$meters m"
    else -> "%.1f km".format(meters / 1000.0)
}

fun formatDuration(seconds: Long): String {
    if (seconds < 0) return "--"
    val h = seconds / 3600
    val m = (seconds % 3600) / 60
    return if (h > 0) "${h} h ${m} min" else if (m > 0) "$m min" else "${seconds}s"
}
