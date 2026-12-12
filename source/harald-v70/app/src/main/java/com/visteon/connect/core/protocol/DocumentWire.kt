package com.visteon.connect.core.protocol

import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.util.zip.CRC32

/** V52/V53: 5509 kind 9, 550B cumulative guest acknowledgement. */
object DocumentWire {
    const val MAX_BYTES = 65536
    const val CHUNK_BYTES = 11
    data class Status(val state: Int, val offset: Int)
    private fun packet(op: Int, id: Int, offset: Int): ByteArray {
        require(id in 1..65535 && offset in 0..MAX_BYTES)
        return ByteArray(20).also {
            it[0]=1; it[1]=9; it[2]=op.toByte()
            ByteBuffer.wrap(it).order(ByteOrder.LITTLE_ENDIAN).putShort(3,id.toShort()).putInt(5,offset)
        }
    }
    fun start(id: Int, slot: Int, bytes: ByteArray): ByteArray {
        require(slot in 0..4 && bytes.size in 1..MAX_BYTES)
        return packet(1,id,bytes.size).also {
            ByteBuffer.wrap(it).order(ByteOrder.LITTLE_ENDIAN).putInt(9,CRC32().apply{update(bytes)}.value.toInt())
            it[13]=slot.toByte()
        }
    }
    fun chunk(id: Int, offset: Int, bytes: ByteArray): ByteArray {
        require(offset in bytes.indices && bytes.size<=MAX_BYTES)
        return packet(2,id,offset).also { bytes.copyInto(it,9,offset,minOf(bytes.size,offset+CHUNK_BYTES)) }
    }
    fun finish(id: Int, size: Int)=packet(3,id,size)
    fun decode(raw: ByteArray?, id: Int, size: Int): Status? {
        if(raw==null || raw.size!=8 || raw[0].toInt()!=1)return null
        val b=ByteBuffer.wrap(raw).order(ByteOrder.LITTLE_ENDIAN)
        if((b.getShort(2).toInt() and 65535)!=id)return null
        val state=raw[1].toInt(); val offset=b.getInt(4)
        if(state !in 0..4 || offset !in 0..size)return null
        if(state in 2..3 && offset!=size)return null
        return Status(state,offset)
    }
}
