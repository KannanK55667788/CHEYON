package com.visteon.connect.core.protocol

/**
 * Provider-neutral maneuver vocabulary. Navigation providers translate their own
 * maneuver types into this set; [ManeuverMapper] decides what the V48 displays can show.
 */
enum class ProviderManeuver {
    UNKNOWN,
    DEPART,
    STRAIGHT,
    TURN_LEFT,
    TURN_RIGHT,
    TURN_SLIGHT_LEFT,
    TURN_SLIGHT_RIGHT,
    TURN_SHARP_LEFT,
    TURN_SHARP_RIGHT,
    U_TURN_LEFT,
    U_TURN_RIGHT,
    ROUNDABOUT_ENTER,
    ROUNDABOUT_EXIT,
    FORK_LEFT,
    FORK_RIGHT,
    MERGE,
    RAMP_LEFT,
    RAMP_RIGHT,
    FERRY,
    DESTINATION,
}

object ManeuverMapper {

    /**
     * Returns the V48 maneuver only when the mapping is unambiguous.
     * Returns null for maneuvers the existing displays cannot represent truthfully;
     * the caller then transmits [Maneuver.NONE] and keeps the full instruction on the phone.
     */
    fun toV48(maneuver: ProviderManeuver): Maneuver? = when (maneuver) {
        ProviderManeuver.STRAIGHT -> Maneuver.STRAIGHT
        ProviderManeuver.TURN_LEFT, ProviderManeuver.TURN_SHARP_LEFT -> Maneuver.LEFT
        ProviderManeuver.TURN_RIGHT, ProviderManeuver.TURN_SHARP_RIGHT -> Maneuver.RIGHT
        ProviderManeuver.TURN_SLIGHT_LEFT -> Maneuver.SLIGHT_LEFT
        ProviderManeuver.TURN_SLIGHT_RIGHT -> Maneuver.SLIGHT_RIGHT
        ProviderManeuver.U_TURN_LEFT, ProviderManeuver.U_TURN_RIGHT -> Maneuver.U_TURN
        ProviderManeuver.ROUNDABOUT_ENTER, ProviderManeuver.ROUNDABOUT_EXIT -> Maneuver.ROUNDABOUT
        ProviderManeuver.DESTINATION -> Maneuver.DESTINATION
        ProviderManeuver.UNKNOWN,
        ProviderManeuver.DEPART,
        ProviderManeuver.FORK_LEFT,
        ProviderManeuver.FORK_RIGHT,
        ProviderManeuver.MERGE,
        ProviderManeuver.RAMP_LEFT,
        ProviderManeuver.RAMP_RIGHT,
        ProviderManeuver.FERRY -> null
    }

    fun toV48OrNone(maneuver: ProviderManeuver): Maneuver = toV48(maneuver) ?: Maneuver.NONE
}
