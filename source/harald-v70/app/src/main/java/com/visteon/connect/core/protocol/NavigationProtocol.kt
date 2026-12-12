package com.visteon.connect.core.protocol

import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.util.UUID

/** GATT identifiers exposed by the existing QNX `bt_gatt_server_v49`. Never change these. */
object VisteonGatt {
    const val ADVERTISED_NAME = "VISTEON-QNX"
    val SERVICE: UUID = UUID.fromString("f0debc9a-7856-4abc-9234-112233445501")
    val LEGACY_NAVIGATION: UUID = UUID.fromString("f0debc9a-7856-4abc-9234-112233445502")
    /** Server-simulated fuel value. Not authoritative vehicle telemetry. */
    val SIMULATED_FUEL: UUID = UUID.fromString("f0debc9a-7856-4abc-9234-112233445503")
    val EXTENDED_NAVIGATION: UUID = UUID.fromString("f0debc9a-7856-4abc-9234-112233445504")
    // V49 has no weather-write characteristic.
    val TELEMETRY: UUID = UUID.fromString("f0debc9a-7856-4abc-9234-112233445505")
    val AUTH_CHALLENGE: UUID = UUID.fromString("f0debc9a-7856-4abc-9234-112233445507")
    val AUTH_RESPONSE: UUID = UUID.fromString("f0debc9a-7856-4abc-9234-112233445508")
    const val DEFAULT_ATT_MTU = 23
    const val MAX_PAYLOAD_AT_DEFAULT_MTU = DEFAULT_ATT_MTU - 3
}

/** Navigation state byte (offset 1) of the extended 5504 characteristic. */
enum class NavigationState(val code: Int) {
    STOPPED(0), ACTIVE(1), REROUTING(2), ARRIVED(3);

    companion object {
        fun fromCode(code: Int): NavigationState? = entries.firstOrNull { it.code == code }
    }
}

/**
 * Maneuver byte (offset 2) of the extended 5504 characteristic.
 * These values are NOT the older one-byte legacy (5502) values.
 */
enum class Maneuver(val code: Int, val label: String) {
    NONE(0, "No maneuver"),
    LEFT(1, "Turn left"),
    RIGHT(2, "Turn right"),
    STRAIGHT(3, "Continue straight"),
    U_TURN(4, "Make a U-turn"),
    SLIGHT_LEFT(5, "Slight left"),
    SLIGHT_RIGHT(6, "Slight right"),
    ROUNDABOUT(7, "Roundabout"),
    DESTINATION(8, "Destination");

    companion object {
        fun fromCode(code: Int): Maneuver? = entries.firstOrNull { it.code == code }
    }
}

/**
 * Strongly typed V48 navigation packet. All 32-bit fields are unsigned.
 * Construction validates every field so an invalid packet can never be encoded.
 */
data class NavigationPacket(
    val state: NavigationState,
    val maneuver: Maneuver,
    val sequence: UInt,
    val distanceToNextTurnM: UInt,
    val remainingDistanceM: UInt,
    val remainingTimeS: UInt,
    val flags: UByte = 0u,
    val version: UByte = PROTOCOL_VERSION,
) {
    init {
        require(version == PROTOCOL_VERSION) { "Unsupported protocol version $version" }
        require(flags == 0.toUByte()) { "Reserved flags must be 0 for protocol v1" }
    }

    companion object {
        const val SIZE_BYTES = 20
        val PROTOCOL_VERSION: UByte = 1u
    }
}

object NavigationPacketEncoder {

    fun encode(packet: NavigationPacket): ByteArray {
        val buffer = ByteBuffer.allocate(NavigationPacket.SIZE_BYTES).order(ByteOrder.LITTLE_ENDIAN)
        buffer.put(packet.version.toByte())
        buffer.put(packet.state.code.toByte())
        buffer.put(packet.maneuver.code.toByte())
        buffer.put(packet.flags.toByte())
        buffer.putInt(packet.sequence.toInt())
        buffer.putInt(packet.distanceToNextTurnM.toInt())
        buffer.putInt(packet.remainingDistanceM.toInt())
        buffer.putInt(packet.remainingTimeS.toInt())
        check(buffer.position() == NavigationPacket.SIZE_BYTES)
        return buffer.array()
    }

    /** Parses a characteristic readback. Returns null if the bytes are not a valid v1 packet. */
    fun decode(bytes: ByteArray?): NavigationPacket? {
        if (bytes == null || bytes.size != NavigationPacket.SIZE_BYTES) return null
        val buffer = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN)
        val version = buffer.get().toUByte()
        val state = NavigationState.fromCode(buffer.get().toInt() and 0xFF) ?: return null
        val maneuver = Maneuver.fromCode(buffer.get().toInt() and 0xFF) ?: return null
        val flags = buffer.get().toUByte()
        if (version != NavigationPacket.PROTOCOL_VERSION || flags != 0.toUByte()) return null
        return NavigationPacket(
            state = state,
            maneuver = maneuver,
            sequence = buffer.getInt().toUInt(),
            distanceToNextTurnM = buffer.getInt().toUInt(),
            remainingDistanceM = buffer.getInt().toUInt(),
            remainingTimeS = buffer.getInt().toUInt(),
        )
    }

    /** Converts user-entered values, rejecting negatives and values above UInt32.MAX. */
    fun uint32OrNull(value: Long): UInt? =
        if (value < 0 || value > UInt.MAX_VALUE.toLong()) null else value.toUInt()
}

fun ByteArray.toHex(separator: String = " "): String =
    joinToString(separator) { "%02X".format(it.toInt() and 0xFF) }

/**
 * Per-connection-session sequence generator.
 *
 * The QNX server rejects duplicate and older sequence numbers, so every transmission
 * takes a fresh value. Zero is reserved as "no packet yet"; after 0xFFFFFFFF the counter
 * wraps to 1. At 1 Hz a wrap takes ~136 years, but the behaviour is defined and tested.
 */
class SequenceCounter(initialLastAccepted: UInt = 0u) {
    @Volatile
    var lastIssued: UInt = initialLastAccepted
        private set

    @Volatile
    var sessionId: Int = 0
        private set

    @Synchronized
    fun next(): UInt {
        lastIssued = if (lastIssued == UInt.MAX_VALUE) 1u else lastIssued + 1u
        return lastIssued
    }

    /** Starts a new confirmed server session. [lastAccepted] comes from a readback when available. */
    @Synchronized
    fun resetForNewSession(lastAccepted: UInt = 0u) {
        lastIssued = lastAccepted
        sessionId += 1
    }
}
