package com.visteon.connect
fun main(){
    check(CockpitSound.parse("CHEYON-SOUND1 65 75 50 80 1")==CockpitSound.Config(65,75,50,80,true))
    check(CockpitSound.parse("CHEYON-SOUND1 0 0 0 0 0")?.enabled==false)
    check(CockpitSound.parse("CHEYON-SOUND1 101 0 0 0 1")==null)
    check(CockpitSound.parse("CHEYON-SOUND1 0 0 0 0 2")==null)
    check(VoiceWire.event("settings").size==3200)
    println("PASS: V59 settings decoder and wire frame")
}
