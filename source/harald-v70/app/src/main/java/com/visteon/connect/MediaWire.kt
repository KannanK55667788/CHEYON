package com.visteon.connect

import java.io.IOException
import java.nio.ByteBuffer
import java.security.MessageDigest

/** V66 CHV2 media frames; independent of Android for regression tests. */
object MediaWire {
    const val BLOCK = 131072
    const val MAX_ASSET = 20 * 1024 * 1024
    fun request(op: String): ByteArray {
        require(op == "status" || op == "manifest" || Regex("asset [12] [0-9]{1,8}").matches(op))
        return ByteArray(3200).also { ("CHEYON-MEDIA-V66:" + op).toByteArray(Charsets.US_ASCII).copyInto(it) }
    }
    fun block(data: ByteArray, size: Int, offset: Int): ByteArray {
        if (size !in 1..MAX_ASSET || offset !in 0 until size || data.size != 8 + minOf(BLOCK, size-offset)) throw IOException("Invalid audio block length")
        val b = ByteBuffer.wrap(data)
        if (b.int != size || b.int != offset) throw IOException("Invalid audio block header")
        return data.copyOfRange(8,data.size)
    }
    fun sha(bytes: ByteArray): String = MessageDigest.getInstance("SHA-256").digest(bytes).joinToString("") { "%02x".format(it.toInt() and 255) }
    fun fresh(age: Long, elapsed: Long): Boolean = age in 0..1499 && elapsed in 0..1499 && age+elapsed<1500
    fun correctDrift(drift:Long,sinceSeek:Long,sinceStart:Long):Boolean = drift>800 && sinceSeek>=2000 && sinceStart>=1500
    // V66 prepare_audio.py already trims/pads the AAC sidecar. Manifest offset is diagnostic only.
    fun target(position: Long, age: Long, elapsed: Long, duration: Long): Long =
        (position+age+elapsed).coerceIn(0L,duration.coerceAtLeast(0L))
}

/** Flags shared between main-thread players and the Bluetooth recording worker. */
object AudioPriority {
    @Volatile var navigation = false
        private set
    @Volatile var navGeneration = 0L
        private set
    @Volatile var video = false
    @Volatile var music = false
    @Volatile var voiceRoute = false
    fun beginNavigation() { if(!navigation) { navGeneration++; navigation=true } }
    @Volatile private var quietUntil=0L
    fun endNavigation() { if(navigation){quietUntil=System.nanoTime()+400_000_000L;navigation=false} }
    fun mediaActive() = video || music
    fun blocksVoice() = navigation || mediaActive() || System.nanoTime()<quietUntil
}
