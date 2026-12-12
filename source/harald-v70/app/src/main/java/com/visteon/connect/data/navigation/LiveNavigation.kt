package com.visteon.connect.data.navigation

import android.annotation.SuppressLint
import android.content.Context
import android.location.Location
import android.location.LocationListener
import android.location.LocationManager
import android.os.Looper
import android.os.SystemClock
import com.visteon.connect.core.ble.BleVehicleClient
import com.visteon.connect.core.protocol.*
import com.visteon.connect.domain.model.*
import com.visteon.connect.data.telemetry.VehicleTelemetry
import com.visteon.connect.data.telemetry.Gear
import kotlinx.coroutines.*
import kotlinx.coroutines.flow.*
import org.json.*
import java.net.URL
import java.net.HttpURLConnection
import java.net.URLEncoder
import java.nio.ByteBuffer
import java.nio.ByteOrder
import kotlin.math.*

data class Geo(val lat: Double, val lon: Double)
data class Destination(val name: String, val point: Geo)
data class Turn(val index: Int, val text: String, val type: Int, val street: String? = null)
data class LiveRoute(val points: List<Geo>, val turns: List<Turn>, val seconds: Long)
data class Weather(val temp: Double, val humidity: Int, val code: Int, val wind: Double, val epoch: Long)
fun enc(s: String) = URLEncoder.encode(s, "UTF-8")
suspend fun jsonRequest(url: String, body: JSONObject? = null): JSONObject = withContext(Dispatchers.IO) {
    val c = URL(url).openConnection() as HttpURLConnection
    try {
        c.connectTimeout = 12000; c.readTimeout = 15000
        c.setRequestProperty("User-Agent", "Harald-Visteon-Prototype/1.0")
        if (body != null) { c.requestMethod = "POST"; c.doOutput = true; c.setRequestProperty("Content-Type", "application/json"); c.outputStream.use { it.write(body.toString().toByteArray()) } }
        check(c.responseCode in 200..299) { "Service HTTP ${c.responseCode}" }
        JSONObject(c.inputStream.bufferedReader().use { it.readText() })
    } finally { c.disconnect() }
}
fun decodePolyline6(s: String): List<Geo> {
    var i = 0; var lat = 0; var lon = 0
    fun delta(): Int { var result = 0; var shift = 0; var b: Int; do { require(i < s.length && shift <= 30); b = s[i++].code - 63; result = result or ((b and 31) shl shift); shift += 5 } while (b >= 32); return if (result and 1 != 0) (result shr 1).inv() else result shr 1 }
    val out = mutableListOf<Geo>(); while (i < s.length) { lat += delta(); lon += delta(); out += Geo(lat / 1e6, lon / 1e6) }; return out
}
fun meters(a: Geo, b: Geo): Double { val r = FloatArray(1); Location.distanceBetween(a.lat,a.lon,b.lat,b.lon,r); return r[0].toDouble() }
class LiveNavigation(private val context: Context, private val scope: CoroutineScope, private val ble: BleVehicleClient, private val telemetry: StateFlow<VehicleTelemetry>) {
    private val lm = context.getSystemService(LocationManager::class.java)
    val position = MutableStateFlow<Geo?>(null)
    val gpsPosition = MutableStateFlow<Geo?>(null)
    val wheelMode = MutableStateFlow(true)
    val selectedStart = MutableStateFlow<Destination?>(null)
    val motionStatus = MutableStateFlow("Wheel-driven bench simulation")
    private val integrator = WheelProgress()
    private var cumulative = DoubleArray(0)
    private var arrived = false
    val bearing = MutableStateFlow(0f)
    val route = MutableStateFlow<LiveRoute?>(null)
    val snapshot = MutableStateFlow<NavigationSnapshot?>(null)
    val weather = MutableStateFlow<Weather?>(null)
    val message = MutableStateFlow("Enable location and wait for GPS")
    private var destination: Destination? = null
    private var routeJob: Job? = null
    private var weatherJob: Job? = null
    private var lastWeather = 0L
    private var lastRoute = 0L
    private var progress = 0.0
    private var running = false
    private var lastFix = 0L
    private val listener = object : LocationListener {
    override fun onLocationChanged(fix: Location) {
        if (fix.accuracy > 75f || SystemClock.elapsedRealtimeNanos() - fix.elapsedRealtimeNanos > 10_000_000_000L) return
        val point = Geo(fix.latitude, fix.longitude)
        gpsPosition.value = point; lastFix = SystemClock.elapsedRealtime()
        if (!wheelMode.value || (route.value == null && selectedStart.value == null)) {
            position.value = point
            if (fix.hasBearing()) bearing.value = fix.bearing
        }
        if (!wheelMode.value) update(point)
        refreshWeather(point)
    }
    override fun onProviderEnabled(provider:String) {}
    override fun onProviderDisabled(provider:String) {}
    override fun onStatusChanged(provider:String?, status:Int, extras:android.os.Bundle?) {}
    }
    init {
        scope.launch {
            while (isActive) {
                delay(250)
                val now = SystemClock.elapsedRealtime()
                if (running && lastFix > 0 && now-lastFix > 5000) {
                    gpsPosition.value = null
                    if (!wheelMode.value || (route.value == null && selectedStart.value == null)) position.value = null
                    if (!wheelMode.value) { snapshot.value = null; message.value = "GPS signal unavailable" }
                }
                if (wheelMode.value) tickWheel(now)
            }
        }
    }
    fun setWheelMode(enabled: Boolean) {
        if (wheelMode.value == enabled) return
        stop(); wheelMode.value = enabled
        position.value = if (enabled) selectedStart.value?.point ?: gpsPosition.value else gpsPosition.value
        motionStatus.value = if (enabled) "Wheel-driven bench simulation" else "Phone GPS navigation"
    }
    fun setStart(d: Destination?) { stop(); selectedStart.value = d; if (wheelMode.value) position.value = d?.point ?: gpsPosition.value }
    private fun tickWheel(now: Long) {
        val r = route.value ?: return
        if (cumulative.size != r.points.size) return
        val t = telemetry.value
        val linked = ble.connection.value.state.isConnected
        val fresh = linked && !t.isDemo && !t.isStale(now, 2000) && t.speedKmh != null && t.gear != null
        val delta = integrator.advance(now, t.speedKmh.takeIf { fresh }, t.updatedAtElapsedMs, fresh && t.gear == Gear.D)
        if (!fresh) {
            motionStatus.value = "Paused — waiting for valid BLE speed and gear"
            snapshot.value = null
            return
        }
        progress = (progress + delta).coerceAtMost(cumulative.last())
        val (i, f) = routeSegment(cumulative, progress)
        val a = r.points[i]; val b = r.points[i+1]
        position.value = Geo(a.lat+(b.lat-a.lat)*f, a.lon+(b.lon-a.lon)*f)
        val lat1 = Math.toRadians(a.lat); val lat2 = Math.toRadians(b.lat); val lon = Math.toRadians(b.lon-a.lon)
        if (cumulative[i+1] > cumulative[i]) bearing.value = ((Math.toDegrees(atan2(sin(lon)*cos(lat2), cos(lat1)*sin(lat2)-sin(lat1)*cos(lat2)*cos(lon)))+360)%360).toFloat()
        arrived = progress >= cumulative.last()
        motionStatus.value = when {
            arrived -> "Arrived — bench route complete"
            t.gear != Gear.D -> "Paused — select D"
            t.speedKmh == 0.0 -> "Paused — wheel stopped"
            else -> "Wheel-driven bench • %.2f km/h".format(t.speedKmh)
        }
        publish(r, arrived, now)
    }
    @SuppressLint("MissingPermission")
    fun startLocation() {
        if (running || androidx.core.content.ContextCompat.checkSelfPermission(context, android.Manifest.permission.ACCESS_FINE_LOCATION) != android.content.pm.PackageManager.PERMISSION_GRANTED) return
        try { lm.requestLocationUpdates(LocationManager.GPS_PROVIDER,1000L,0f,listener,Looper.getMainLooper()); running=true } catch(e:Exception) { message.value = "GPS unavailable: ${e.message}" }
    }
    fun stopLocation() { lm.removeUpdates(listener); running=false; gpsPosition.value=null; position.value=null; lastFix=0; weatherJob?.cancel(); weatherJob=null }
    suspend fun search(query: String): List<Destination> {
        val near=gpsPosition.value; val bias=near?.let { "&lat=${it.lat}&lon=${it.lon}" } ?: ""
        val f=jsonRequest("${com.visteon.connect.BuildConfig.PHOTON_URL}?q=${enc(query)}&limit=6$bias").getJSONArray("features")
        return (0 until f.length()).map { i -> val item=f.getJSONObject(i); val p=item.getJSONObject("properties"); val xy=item.getJSONObject("geometry").getJSONArray("coordinates"); Destination(listOf("name","city","state","country").map { p.optString(it) }.filter { it.isNotBlank() }.distinct().joinToString(", "),Geo(xy.getDouble(1),xy.getDouble(0))) }
    }
    fun navigate(d: Destination) { val from=(if (wheelMode.value) selectedStart.value?.point ?: gpsPosition.value else gpsPosition.value) ?: run { message.value="Choose a start location or wait for GPS fix"; return }; destination=d; requestRoute(from,d) }
    private fun requestRoute(from: Geo,d:Destination) {
        routeJob?.cancel(); integrator.reset(); arrived=false; cumulative=DoubleArray(0); lastRoute=SystemClock.elapsedRealtime(); message.value="Calculating route…"; snapshot.value=null; route.value=null
        routeJob=scope.launch { try {
            fun loc(p:Geo)=JSONObject().put("lat",p.lat).put("lon",p.lon)
            val req=JSONObject().put("locations",JSONArray().put(loc(from)).put(loc(d.point))).put("costing","auto").put("units","kilometers")
            val trip=jsonRequest(com.visteon.connect.BuildConfig.VALHALLA_URL,req).getJSONObject("trip"); val leg=trip.getJSONArray("legs").getJSONObject(0); val pts=decodePolyline6(leg.getString("shape")); require(pts.size>=2)
            val ms=leg.getJSONArray("maneuvers"); val turns=(0 until ms.length()).map { val m=ms.getJSONObject(it); Turn(m.getInt("begin_shape_index").coerceIn(0,pts.lastIndex),m.getString("instruction"),m.getInt("type"),listOf("street_names","begin_street_names").firstNotNullOfOrNull { key -> m.optJSONArray(key)?.let { names -> (0 until names.length()).map { names.optString(it) }.firstOrNull { it.isNotBlank() && !it.equals("null", ignoreCase=true) } } }) }
            require(turns.isNotEmpty()); cumulative=DoubleArray(pts.size); for (i in 1 until pts.size) cumulative[i]=cumulative[i-1]+meters(pts[i-1],pts[i]); require(cumulative.last()>0)
            progress=0.0; integrator.reset(); arrived=false
            route.value=LiveRoute(pts,turns,trip.getJSONObject("summary").getDouble("time").toLong())
            if (wheelMode.value) { position.value=pts.first(); message.value="Route ready — rotate wheel in D"; tickWheel(SystemClock.elapsedRealtime()) } else gpsPosition.value?.let(::update)
        } catch(e:CancellationException){throw e} catch(e:Exception){message.value="Route failed: ${e.message}"; snapshot.value=null} }
    }
    private fun update(p:Geo) {
        val r=route.value ?: return; if (cumulative.size != r.points.size) return
        var best=Double.MAX_VALUE; var along=0.0
        for(i in 0 until r.points.lastIndex) { val a=r.points[i]; val b=r.points[i+1]; val scale=cos(Math.toRadians(p.lat)); val x=(b.lon-a.lon)*scale; val y=b.lat-a.lat; val px=(p.lon-a.lon)*scale; val py=p.lat-a.lat; val t=if(x*x+y*y==0.0) 0.0 else ((px*x+py*y)/(x*x+y*y)).coerceIn(0.0,1.0); val dist=meters(p,Geo(a.lat+t*(b.lat-a.lat),a.lon+t*(b.lon-a.lon))); val at=cumulative[i]+t*(cumulative[i+1]-cumulative[i]); if(dist<best && at>=progress-40 && at<=progress+1000){best=dist;along=at} }
        if(best>80) { snapshot.value=null; message.value="Off route — waiting to reroute"; if(SystemClock.elapsedRealtime()-lastRoute>15000) destination?.let { requestRoute(p,it) }; return }
        progress=max(progress,along); val remaining=(cumulative.last()-progress).coerceAtLeast(0.0)
        arrived=remaining<25 && meters(p,r.points.last())<35
        publish(r,arrived,SystemClock.elapsedRealtime())
    }
    private fun publish(r: LiveRoute, arrived: Boolean, now: Long) {
        val remaining=if (arrived) 0.0 else (cumulative.last()-progress).coerceAtLeast(0.0)
        val turn=r.turns.firstOrNull { cumulative[it.index]>progress+0.01 } ?: r.turns.last()
        val distance=if (arrived) 0.0 else (cumulative[turn.index]-progress).coerceAtLeast(0.0)
        val m=when(turn.type){4,5,6->ProviderManeuver.DESTINATION;9->ProviderManeuver.TURN_SLIGHT_RIGHT;10->ProviderManeuver.TURN_RIGHT;11->ProviderManeuver.TURN_SHARP_RIGHT;12->ProviderManeuver.U_TURN_RIGHT;13->ProviderManeuver.U_TURN_LEFT;14->ProviderManeuver.TURN_SHARP_LEFT;15->ProviderManeuver.TURN_LEFT;16->ProviderManeuver.TURN_SLIGHT_LEFT;26->ProviderManeuver.ROUNDABOUT_ENTER;27->ProviderManeuver.ROUNDABOUT_EXIT;7,8,17,22,25->ProviderManeuver.STRAIGHT;18,20,23->ProviderManeuver.TURN_SLIGHT_RIGHT;19,21,24->ProviderManeuver.TURN_SLIGHT_LEFT;else->ProviderManeuver.UNKNOWN}
        val currentRoad=r.turns.lastOrNull { cumulative[it.index]<=progress+0.01 && !it.street.isNullOrBlank() }?.street
        message.value=if(arrived) "You have arrived" else turn.text
        snapshot.value=NavigationSnapshot(if(arrived) NavigationState.ARRIVED else NavigationState.ACTIVE,if(arrived) ProviderManeuver.DESTINATION else m,distance.toLong(),remaining.toLong(),(r.seconds*remaining/cumulative.last().coerceAtLeast(1.0)).toLong(),message.value,currentRoad=currentRoad,nextRoad=turn.street,capturedAtElapsedMs=now,source=if (wheelMode.value) NavigationSource.WHEEL_BENCH else NavigationSource.VALHALLA,nextTurnIndex=turn.index)
    }
    fun stop(){routeJob?.cancel(); integrator.reset(); cumulative=DoubleArray(0); progress=0.0; arrived=false; route.value=null; snapshot.value=null; destination=null; message.value="Choose a destination"; motionStatus.value=if(wheelMode.value) "Wheel-driven bench simulation" else "Phone GPS navigation"}
    private fun refreshWeather(p:Geo) {
        val now=SystemClock.elapsedRealtime(); if(weatherJob?.isActive==true || (lastWeather!=0L && now-lastWeather<900000))return; lastWeather=now
        weatherJob=scope.launch { try { val j=jsonRequest("https://api.open-meteo.com/v1/forecast?latitude=${p.lat}&longitude=${p.lon}&current=temperature_2m,relative_humidity_2m,weather_code,wind_speed_10m").getJSONObject("current"); val w=Weather(j.getDouble("temperature_2m"),j.getInt("relative_humidity_2m"),j.getInt("weather_code"),j.getDouble("wind_speed_10m"),System.currentTimeMillis()/1000); weather.value=w } catch(e:CancellationException){throw e} catch(e:Exception){lastWeather=SystemClock.elapsedRealtime()-840000} }
    }
}
