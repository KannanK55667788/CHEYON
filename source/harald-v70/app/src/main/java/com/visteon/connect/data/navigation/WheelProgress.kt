package com.visteon.connect.data.navigation

/** Monotonic-time bench distance integration. No GPS movement or synthetic speed. */
class WheelProgress {
    private var previousTick: Long? = null
    private var previousEligible = false
    fun reset() { previousTick = null; previousEligible = false }
    fun advance(nowMs: Long, speedKmh: Double?, sampleAtMs: Long?, drive: Boolean): Double {
        val age = sampleAtMs?.let { nowMs - it }
        val eligible = drive && speedKmh != null && speedKmh.isFinite() && speedKmh >= 0.0 && age != null && age in 0L..2000L
        val dt = previousTick?.let { nowMs - it } ?: 0L
        val distance = if (eligible && previousEligible && dt in 1L..500L) speedKmh!! / 3.6 * dt / 1000.0 else 0.0
        previousTick = nowMs
        previousEligible = eligible
        return distance
    }
}

/** Locate a point by distance along a polyline, skipping duplicate vertices. */
fun routeSegment(cumulative: DoubleArray, distance: Double): Pair<Int, Double> {
    require(cumulative.size >= 2)
    val d = distance.coerceIn(0.0, cumulative.last())
    var i = cumulative.binarySearch(d).let { if (it >= 0) it else -it - 2 }.coerceIn(0, cumulative.size - 2)
    while (i < cumulative.size - 2 && cumulative[i+1] <= cumulative[i]) i++
    val span = cumulative[i+1] - cumulative[i]
    return i to if (span > 0) ((d-cumulative[i])/span).coerceIn(0.0,1.0) else 0.0
}
