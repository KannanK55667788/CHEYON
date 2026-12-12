package com.visteon.connect

import java.io.*
import java.net.SocketTimeoutException

/** Same CHV1/CHV2 framing as V57; V58 events use an authenticated reserved PCM-sized control frame. */
object VoiceWire {
    fun describe(e:Throwable):String = when(e){
        is EOFException -> "Pi or proxy closed the socket before the complete reply arrived (EOF). Check bridge and proxy logs."
        is SocketTimeoutException -> "Timed out waiting for Pi or audio proxy. Check server processing time."
        else -> e.message?.takeIf{it.isNotBlank()}?.let{"${e.javaClass.simpleName}: $it"} ?: e.javaClass.simpleName
    }
    fun event(name:String):ByteArray {
        require(name in listOf("listening","playing","idle","error","settings"))
        val payload=ByteArray(3200)
        ("CHEYON-EVENT-V58:"+name).toByteArray(Charsets.US_ASCII).copyInto(payload)
        return payload
    }
    fun navigation(text:String):ByteArray {
        val payload=ByteArray(3200)
        val b=("CHEYON-NAV-V63:"+text.take(240)).toByteArray(Charsets.UTF_8)
        require(b.size<payload.size);b.copyInto(payload);return payload
    }
    fun exchange(input:InputStream,output:OutputStream,key:String,pcm:ByteArray,continuous:Boolean):ByteArray {
        require(key.length==32 && key.all{it in '0'..'9'||it in 'a'..'f'}) { "Invalid bridge token" }
        val out=DataOutputStream(output);out.writeBytes(if(continuous) "CHV2" else "CHV1");out.writeBytes(key);out.writeInt(pcm.size);out.write(pcm);out.flush()
        val inp=DataInputStream(input);val code=inp.readUnsignedByte();val n=inp.readInt()
        if(code !in 0..1 || n !in 0..2000000)throw IOException("Invalid bridge response header: status=$code length=$n")
        val data=ByteArray(n);inp.readFully(data)
        if(code!=0)throw IOException(String(data,Charsets.UTF_8).ifBlank{"Pi rejected audio request"})
        return data
    }
}
