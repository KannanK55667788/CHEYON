package com.visteon.connect

import android.content.Context
import java.net.Socket
import java.net.InetSocketAddress
import java.util.concurrent.locks.ReentrantLock

/** Serialized with the audio worker so the single-request QNX proxy is not flooded. */
object CockpitSound {
    data class Config(val media:Int,val navigation:Int,val call:Int,val speech:Int,val enabled:Boolean)
    @Volatile private var lastConfig:Config?=null
    @Volatile private var updatedAt=0L
    var current:Config?
        get()=lastConfig
        set(value){lastConfig=value;updatedAt=if(value==null)0L else System.nanoTime()}
    fun status():String {
        val config=current ?: return "CHEYON switch: waiting for server settings"
        val stale=System.nanoTime()-updatedAt>10_000_000_000L
        return "CHEYON switch: ${if(config.enabled) "ON" else "OFF"}${if(stale) " (last confirmed)" else " (confirmed)"} · Speech ${config.speech}%"
    }
    val wireLock=ReentrantLock()
    fun parse(text:String):Config? {
        val p=text.trim().split(Regex("\\s+"));if(p.size!=6||p[0]!="CHEYON-SOUND1")return null
        val v=p.drop(1).map{it.toIntOrNull()?:return null}
        if(v.take(4).any{it !in 0..100}||v[4] !in 0..1)return null
        return Config(v[0],v[1],v[2],v[3],v[4]==1)
    }
    fun poll(context:Context,host:String,key:String,stillCurrent:()->Boolean={true}):Config? {
        try {
            val config=parse(String(VoiceConnection.request(context,host,key,VoiceWire.event("settings"),1500,true),Charsets.UTF_8)) ?: return null
            if(!stillCurrent())return null
            current=config
            return config
        }catch(e:Exception){android.util.Log.w("CHEYON","Sound sync: ${VoiceWire.describe(e)}");return null}
    }
    fun navUsable():Boolean = fresh() || (current!=null && wireLock.isLocked && System.nanoTime()-updatedAt<120_000_000_000L)
    fun fresh():Boolean = current!=null && System.nanoTime()-updatedAt<8_000_000_000L
}
