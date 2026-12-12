package com.visteon.connect

/** Linear mono PCM resampling for Bluetooth call audio. */
internal object VoicePcm {
    fun resample(input: ShortArray, from: Int, to: Int): ShortArray {
        require(from > 0 && to > 0)
        if (input.isEmpty() || from == to) return input
        val size = maxOf(1, (input.size.toLong() * to / from).toInt())
        return ShortArray(size) { i ->
            val pos = i.toDouble() * from / to
            val left = pos.toInt().coerceIn(0, input.lastIndex)
            val right = minOf(left + 1, input.lastIndex)
            val f = pos - left
            (input[left] * (1 - f) + input[right] * f).toInt().coerceIn(-32768,32767).toShort()
        }
    }
}
