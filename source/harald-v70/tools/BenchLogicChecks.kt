import com.visteon.connect.data.telemetry.*
import com.visteon.connect.data.navigation.*
import com.visteon.connect.core.protocol.*
import kotlin.math.abs

fun verifyBenchLogic() {
    fun hex(s: String) = s.split(" ").map { it.toInt(16).toByte() }.toByteArray()
    val fast = decodeV49(hex("01 87 03 47 00 55 77 13 C5 0D 00 00 00 00 00 00 00 00 2B 00"), 1000)!!
    check(fast.speedKmh == 49.83 && fast.motorRpm == 3525 && fast.gear == Gear.D && fast.fuelPct == 71.0 && fast.batteryRawAdc == 85 && fast.readSequence == 43)
    check(fast.batterySocPct == 33.0 && fast.batteryVoltageV == null && fast.batteryCurrentA == null && fast.wheelPulses == null)
    val invalid = decodeV49(hex("01 85 03 47 00 50 00 00 00 00 00 00 00 00 00 00 00 00 1D 00"), 1000)!!
    check(invalid.speedKmh == null && invalid.motorRpm == null && invalid.gear == Gear.D)
    val zero = decodeV49(hex("01 87 00 3E 00 48 00 00 00 00 00 00 00 00 00 00 00 00 05 00"), 1000)!!
    check(zero.speedKmh == 0.0 && zero.gear == Gear.P && zero.fuelPct == 62.0)
    val all = decodeV49(hex("01 FF 03 64 32 90 10 0E 64 00 80 0C 18 FC FF FF FF FF FF FF"), 1000)!!
    check(all.batteryVoltageV == 3.2 && all.batteryCurrentA == -1.0 && all.wheelPulses == 4294967295L && all.batterySocPct == 50.0 && all.readSequence == 65535)
    check(decodeV49(ByteArray(19),0) == null && decodeV49(ByteArray(20),0) == null)
    check(fast.isStale(3001,2000) && !fast.isStale(3000,2000))
    println("PASS V49 telemetry: captured real packets, invalid flags, signed current, unsigned pulses, freshness")
    val w = WheelProgress()
    check(w.advance(0,36.0,0,true) == 0.0)
    var distance = 0.0
    for (now in 250L..1000L step 250) distance += w.advance(now,36.0,0,true)
    check(abs(distance-10.0) < 1e-8)
    check(w.advance(1250,0.0,1250,true) == 0.0)
    check(w.advance(1500,36.0,1500,false) == 0.0)
    check(w.advance(1750,36.0,1750,true) == 0.0)
    check(w.advance(2000,36.0,1750,true) == 2.5)
    check(w.advance(4000,36.0,1750,true) == 0.0)
    check(w.advance(4250,36.0,4250,true) == 0.0)
    check(w.advance(4500,null,4500,true) == 0.0)
    check(w.advance(4750,36.0,4750,true) == 0.0)
    check(w.advance(6000,36.0,6000,true) == 0.0)
    w.reset(); check(w.advance(6250,36.0,6250,true) == 0.0)
    println("PASS Wheel progress: 36 km/h = 10 m/s; zero speed, non-D, invalid/stale samples, no catch-up after stall")
    check(routeSegment(doubleArrayOf(0.0,100.0,250.0),175.0) == (1 to 0.5))
    check(routeSegment(doubleArrayOf(0.0,100.0,250.0),500.0) == (1 to 1.0))
    check(routeSegment(doubleArrayOf(0.0,0.0,100.0),25.0) == (1 to 0.25))
    println("PASS Route interpolation: segment crossing, arrival clamp and duplicate points")
    val nav = NavigationPacket(NavigationState.ACTIVE,Maneuver.RIGHT,206u,250u,1200u,90u)
    val bytes = NavigationPacketEncoder.encode(nav)
    check(bytes.contentEquals(hex("01 01 02 00 CE 00 00 00 FA 00 00 00 B0 04 00 00 5A 00 00 00")))
    check(NavigationPacketEncoder.decode(bytes) == nav)
    println("PASS Navigation 5504: expected 20-byte little-endian vector")
}
fun main() { verifyBenchLogic() }
