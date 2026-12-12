package com.visteon.connect.data.telemetry

enum class Gear { P, R, N, D }

/**
 * Every field is nullable: null means "no genuine source", rendered as "--".
 * Power is derived only when both voltage and current are valid.
 * Sign convention: positive current = discharge from the battery to the motor.
 */
data class VehicleTelemetry(
    val speedKmh: Double? = null,
    val batteryRawAdc: Int? = null,
    val wheelPulses: Long? = null,
    val readSequence: Int? = null,
    val motorRpm: Int? = null,
    val gear: Gear? = null,
    val batterySocPct: Double? = null,
    val fuelPct: Double? = null,
    val batteryVoltageV: Double? = null,
    val batteryCurrentA: Double? = null,
    val odometerKm: Double? = null,
    val tripKm: Double? = null,
    val throttlePct: Double? = null,
    val motorOk: Boolean? = null,
    val reverseCameraOk: Boolean? = null,
    val sensorsValid: Boolean? = null,
    val updatedAtElapsedMs: Long? = null,
    val isDemo: Boolean = false,
) {
    val powerKw: Double?
        get() = if (batteryVoltageV != null && batteryCurrentA != null) batteryVoltageV * batteryCurrentA / 1000.0 else null

    fun isStale(nowElapsedMs: Long, thresholdMs: Long = 5_000): Boolean =
        updatedAtElapsedMs == null || nowElapsedMs - updatedAtElapsedMs !in 0L..thresholdMs

    companion object {
        val UNAVAILABLE = VehicleTelemetry()
    }
}

/** Pure packet decoder, also exercised by unit tests. */
fun decodeV49(raw: ByteArray?, nowMs: Long): VehicleTelemetry? {
    if (raw == null || raw.size != 20 || raw[0].toInt() != 1) return null
    fun u8(i: Int) = raw[i].toInt() and 255
    fun u16(i: Int) = u8(i) or (u8(i+1) shl 8)
    fun has(bit: Int) = u8(1) and (1 shl bit) != 0
    return VehicleTelemetry(
        gear = Gear.entries.getOrNull(u8(2)).takeIf { has(2) },
        fuelPct = u8(3).takeIf { has(0) && it <= 100 }?.toDouble(),
        batterySocPct = u8(4).takeIf { has(6) && it <= 100 }?.toDouble() ?: u8(5).takeIf { has(7) }?.let { ((it*100+127)/255).toDouble() },
        batteryRawAdc = u8(5).takeIf { has(7) },
        speedKmh = u16(6).takeIf { has(1) }?.div(100.0),
        motorRpm = u16(8).takeIf { has(1) },
        batteryVoltageV = u16(10).takeIf { has(3) }?.div(1000.0),
        batteryCurrentA = u16(12).toShort().toInt().takeIf { has(4) }?.div(1000.0),
        wheelPulses = (u16(14).toLong() or (u16(16).toLong() shl 16)).takeIf { has(5) },
        readSequence = u16(18), updatedAtElapsedMs = nowMs, sensorsValid = u8(1) != 0,
    )
}
