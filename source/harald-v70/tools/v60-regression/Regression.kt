package com.visteon.connect
fun main(){
    val key="a".repeat(32)
    check(VoiceBridgeSettings.resolveHost(null,"10.209.193.156",key)=="10.209.193.156")
    check(VoiceBridgeSettings.resolveHost("10.2.3.4","10.209.193.156",key)=="10.2.3.4")
    check(VoiceBridgeSettings.resolveHost("0.0.0.0","10.209.193.156",key)=="10.209.193.156")
    check(VoiceBridgeSettings.resolveHost(null,"",key)==null)
    check(VoiceBridgeSettings.resolveHost(null,"10.209.193.156","bad")==null)
    CockpitSound.current=CockpitSound.parse("CHEYON-SOUND1 65 75 30 80 0")
    check(CockpitSound.current?.enabled==false && CockpitSound.status().contains("OFF"))
    CockpitSound.current=CockpitSound.parse("CHEYON-SOUND1 65 75 30 80 1")
    check(CockpitSound.current?.enabled==true && CockpitSound.status().contains("ON"))
    check(CockpitSound.current?.speech==80)
    CockpitSound.current=null
    check(CockpitSound.status().contains("waiting"))
    check(VoiceWire.event("playing").size==3200)
    check(CockpitSound.parse("CHEYON-SOUND1 65 75 30 80 2")==null)
    println("PASS: V60 saved IP fallback, discovery precedence, invalid token rejection, ON/OFF decoding, unknown state, speech gain, event framing")
}
