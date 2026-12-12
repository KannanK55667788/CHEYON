package com.visteon.connect

import android.content.Context
import android.net.ConnectivityManager
import android.net.NetworkCapabilities
import java.io.IOException
import java.net.InetSocketAddress
import java.net.Socket
import java.util.concurrent.TimeUnit

/** Local Wi-Fi transport even when cellular is the default network. Only configured or approved BLE IPs. */
object VoiceConnection {
    @Volatile private var successful: String? = null
    fun candidates(discovered:String?, saved:String, key:String):List<String> {
        val ips=listOfNotNull(discovered,saved.trim()).distinct().filter { VoiceBridgeSettings.valid(it,key) && it != "0.0.0.0" }
        return ips.sortedBy { if(it==successful) 0 else 1 }
    }
    fun socket(context:Context):Socket {
        val cm=context.getSystemService(ConnectivityManager::class.java) ?: throw IOException("Network manager unavailable")
        val wifi=cm.allNetworks.firstOrNull { cm.getNetworkCapabilities(it)?.hasTransport(NetworkCapabilities.TRANSPORT_WIFI)==true }
        return wifi?.socketFactory?.createSocket() ?: throw IOException("Connect phone to the same Wi-Fi hotspot as Raspberry Pi (not cellular).")
    }
    fun request(context:Context, host:String,key:String,data:ByteArray, timeout:Int=3000, quick:Boolean=false):ByteArray {
        val lock=CockpitSound.wireLock
        if(!lock.tryLock(if(quick) 60L else 300L,TimeUnit.MILLISECONDS))throw IOException("Audio bridge busy")
        try{return socket(context).use { s ->
            s.connect(InetSocketAddress(host,8095),if(quick) 1000 else 2000);s.soTimeout=timeout;s.tcpNoDelay=true
            VoiceWire.exchange(s.getInputStream(),s.getOutputStream(),key,data,true)
        }}finally{lock.unlock()}
    }
    fun resolve(context:Context,discovered:String?,saved:String,key:String):String {
        val ips=candidates(discovered,saved,key)
        if(ips.isEmpty())throw IOException("Save current Pi Wi-Fi IP and bridge token in Settings.")
        val errors=mutableListOf<String>()
        for(h in ips){
            try{
                val ready=String(request(context,h,key,ByteArray(0)),Charsets.UTF_8)
                if(!ready.startsWith("CHEYON"))throw IOException("Unexpected bridge reply")
                successful=h;return h
            }catch(e:Exception){errors.add("$h:8095 ${VoiceWire.describe(e)}")}
        }
        successful=null
        throw IOException("Voice bridge unreachable. Verify Pi bcm0 IP and proxy, same hotspot, client isolation OFF. ${errors.joinToString("; ")}")
    }
    fun preferred(discovered:String?,saved:String,key:String):String? = candidates(discovered,saved,key).firstOrNull()
}
