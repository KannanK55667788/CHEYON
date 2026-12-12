package com.visteon.connect

import android.content.Context

object VoiceBridgeSettings {
    fun prefs(context: Context) = context.getSharedPreferences("cheyon_voice_bridge", Context.MODE_PRIVATE)
    fun tokenValid(token:String):Boolean = token.length==32 && token.all{it in '0'..'9' || it in 'a'..'f'}
    fun resolveHost(discovered:String?, saved:String, token:String):String? =
        listOfNotNull(discovered,saved).firstOrNull { valid(it,token) && it != "0.0.0.0" }
    fun valid(host: String, token: String): Boolean {
        val parts = host.split('.')
        return parts.size == 4 && parts.all { it.isNotEmpty() && it.all { c -> c in '0'..'9' } && (it.toIntOrNull() ?: -1) in 0..255 } && token.length == 32 && token.all { it in '0'..'9' || it in 'a'..'f' }
    }
}
