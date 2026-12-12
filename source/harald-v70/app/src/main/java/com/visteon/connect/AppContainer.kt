package com.visteon.connect

import android.content.Context
import android.os.SystemClock
import com.visteon.connect.core.ble.BleVehicleClient
import com.visteon.connect.core.ble.DiagnosticsStore
import com.visteon.connect.core.ble.LogLevel
import com.visteon.connect.data.music.MusicController
import com.visteon.connect.data.music.MusicLibrary
import com.visteon.connect.data.navigation.GoogleNavigationProvider
import com.visteon.connect.data.navigation.NavigationTransmitter
import com.visteon.connect.data.navigation.SimulatedNavigationProvider
import com.visteon.connect.data.settings.AppMode
import com.visteon.connect.data.settings.AppSettings
import com.visteon.connect.data.settings.SettingsRepository
import com.visteon.connect.data.telemetry.BleVehicleTelemetryProvider
import com.visteon.connect.data.telemetry.DemoVehicleTelemetryProvider
import com.visteon.connect.data.telemetry.VehicleTelemetry
import com.visteon.connect.domain.model.NavigationSnapshot
import com.visteon.connect.service.NavigationTransmissionService
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.SharingStarted
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.combine
import kotlinx.coroutines.flow.stateIn
import kotlinx.coroutines.launch
import kotlinx.coroutines.delay
import kotlinx.coroutines.isActive
import com.visteon.connect.data.navigation.CompanionWire
import com.visteon.connect.core.ble.GattResult

/** Manual dependency container. Singletons live for the process lifetime. */
class AppContainer(private val context: Context) {

    val scope = CoroutineScope(SupervisorJob() + Dispatchers.Main.immediate)
    private val elapsed: () -> Long = SystemClock::elapsedRealtime

    val settingsRepository = SettingsRepository(context)
    val settings: StateFlow<AppSettings?> = settingsRepository.settings.stateIn(scope, SharingStarted.Eagerly, null)

    data class VoiceEndpoint(val sessionId:Long,val host:String)
    val voiceEndpoint=MutableStateFlow<VoiceEndpoint?>(null)
    val diagnostics = DiagnosticsStore()
    val ble = BleVehicleClient(context, scope, diagnostics)
    val transmitter = NavigationTransmitter(scope, ble, diagnostics, elapsed)

    val simulator = SimulatedNavigationProvider(scope, elapsed)
    val google = GoogleNavigationProvider()

    private val liveTelemetry = BleVehicleTelemetryProvider(scope, ble)

    val music = MusicController(context, scope, MusicLibrary(context))
    val videoSound = VideoSoundController(context,scope,music)

    private val _benchTest = MutableStateFlow(false)
    /** Session-only flag. Simulator packets reach the vehicle only when this is true. */
    val benchTest: StateFlow<Boolean> = _benchTest.asStateFlow()

    val navigation = com.visteon.connect.data.navigation.LiveNavigation(context, scope, ble, liveTelemetry.telemetry)
    val activeSnapshot = navigation.snapshot

    val telemetry: StateFlow<VehicleTelemetry> = liveTelemetry.telemetry

    data class VoiceQuery(val kind:Int,val text:String,val received:Long,val sessionId:Long)
    val voiceQuery=MutableStateFlow<VoiceQuery?>(null)
    fun voiceParked():Boolean { val t=telemetry.value;return t.gear==com.visteon.connect.data.telemetry.Gear.P&&t.motorRpm==0&&!t.isStale(elapsed(),2000) }
    val telemetryHistory = liveTelemetry.history

    val liveTelemetryUnavailableReason: String = liveTelemetry.unavailableReason

    init {
        scope.launch {
            var seq=0
            var cycle=0
            var lastRoute: com.visteon.connect.data.navigation.LiveRoute? = null
            var routeSession: Long? = null
            var routeSentAt=0L
            var routeFrames: List<ByteArray> = emptyList()
            var routeIndex=0
            var lastMediaSeq=-1
            var querySeq=-1;var queryKind=0;var queryCount=0;var queryPart=0
            val queryBuffer=java.io.ByteArrayOutputStream()
            var mediaSession: Long?=null
            var displayRoute: com.visteon.connect.data.navigation.LiveRoute? = null
            var displaySession: Long? = null
            var lastDisplay: NavigationSnapshot? = null
            while(isActive){
                if(ble.hasCompanion()){
                    val ms=ble.session.value?.id
                    if(ms!=mediaSession){mediaSession=ms;lastMediaSeq=-1;querySeq=-1;queryPart=0;queryBuffer.reset();voiceQuery.value=null}
                    val command=ble.readMediaCommand()
                    if(command!=null&&command.size==4&&command[0].toInt()==1){val op=command[1].toInt();val id=(command[2].toInt() and 255) or ((command[3].toInt() and 255) shl 8)
                        if(op in 1..6&&id!=lastMediaSeq&&ble.session.value?.id==ms){lastMediaSeq=id;when(op){1->music.previous();2->music.togglePlay();3->music.next();4->music.player.play();5->music.player.pause();6->stopNavigation()}}
                    }
                    // Read at most two short fragments per cycle, never block navigation on a search.
                    repeat(2){
                        val q=ble.readVoiceQuery()
                        if(q!=null&&q.size==20&&q[0].toInt()==1&&q[1].toInt() in 33..35){
                            val kind=q[1].toInt();val id=q[2].toInt() and 255;val part=q[3].toInt();val count=q[4].toInt()
                            if(part==0&&count in 1..6){queryBuffer.reset();querySeq=id;queryKind=kind;queryCount=count;queryPart=0}
                            if(id==querySeq&&kind==queryKind&&count==queryCount&&part==queryPart&&part in 0 until count){
                                queryBuffer.write(q,5,15);queryPart++
                                if(queryPart==count){val text=queryBuffer.toByteArray().takeWhile{it.toInt()!=0}.toByteArray().toString(Charsets.US_ASCII).trim();querySeq=-1
                                    if(text.isNotEmpty()&&ms!=null&&ble.session.value?.id==ms&&voiceParked())voiceQuery.value=VoiceQuery(kind,text,elapsed(),ms)
                                }
                            }
                        }
                    }
                    val currentRoute=navigation.route.value
                    val sessionId=ble.session.value?.id
                    if(currentRoute!==lastRoute||routeSession!=sessionId){
                        routeFrames=CompanionWire.route(++seq,currentRoute?.points?.map{it.lat to it.lon}.orEmpty());routeIndex=0;lastRoute=currentRoute;routeSession=sessionId
                    }else if(routeIndex>=routeFrames.size&&elapsed()-routeSentAt>30000){routeIndex=0}
                    val n=activeSnapshot.value?.takeIf { elapsed()-it.capturedAtElapsedMs < 2500 }
                    // Route/position display must not erase itself on a transient missing speed sample.
                    // Never use retained display metadata to drive the navigation heartbeat.
                    if(currentRoute!==displayRoute || sessionId!=displaySession){displayRoute=currentRoute;displaySession=sessionId;lastDisplay=null}
                    if(n!=null && currentRoute!=null)lastDisplay=n
                    val display = n ?: lastDisplay.takeIf { currentRoute!=null && navigation.wheelMode.value }
                    val pos=navigation.position.value.takeIf { currentRoute!=null && (n!=null || navigation.wheelMode.value) }
                    val paused=n==null && pos!=null
                    val w=navigation.weather.value?.takeIf { System.currentTimeMillis()/1000-it.epoch in 0L..1800L }
                    val m=music.state.value
                    val track=m.current
                    val arrival=java.util.Calendar.getInstance().apply { add(java.util.Calendar.SECOND,(display?.remainingTimeS ?: 0L).coerceIn(0,604800).toInt()) }
                    val frames=mutableListOf(CompanionWire.position(++seq,pos?.lat,pos?.lon,arrival.get(java.util.Calendar.HOUR_OF_DAY)*60+arrival.get(java.util.Calendar.MINUTE),paused,navigation.bearing.value.toDouble(),navigation.wheelMode.value), CompanionWire.media(++seq,track!=null,m.isPlaying,m.positionMs/1000,(m.durationMs?:0)/1000))
                    val road = if(currentRoute==null) "" else CompanionWire.roadLabel(
                        asciiRoad(display?.currentRoad), asciiRoad(display?.nextRoad),
                        asciiRoad(display?.instruction), asciiRoad(currentRoute.turns.firstOrNull()?.street))
                    if(cycle%5==0) diagnostics.log(LogLevel.INFO,"COMPANION","road=${road.take(60)} roadChars=${road.length} posValid=${pos!=null} paused=$paused route=${currentRoute!=null}")
                    val roadFrames=CompanionWire.text(3,++seq,road.take(60))
                    frames.addAll(0,roadFrames)
                    when(cycle++%3){
                        0->frames += CompanionWire.temp(++seq,w?.temp)
                        1->frames += CompanionWire.text(4,++seq,track?.title.orEmpty().take(90))
                        2->frames += CompanionWire.text(5,++seq,track?.artist.orEmpty().take(60))
                    }
                    var ok=true
                    for(frame in frames){
                        if(ble.session.value?.id!=sessionId){ok=false;break}
                        val result=ble.writeCompanion(frame)
                        if(result !is GattResult.Success){diagnostics.log(LogLevel.WARN,"COMPANION","kind=${frame[1]} part=${frame[3]} result=$result"); if(result is GattResult.Timeout || ble.session.value?.id!=sessionId){ok=false;break}}
                        delay(35)
                    }
                    if(ok){repeat(2){if(routeIndex<routeFrames.size&&ok&&ble.session.value?.id==sessionId){val result=ble.writeCompanion(routeFrames[routeIndex]);if(result is GattResult.Success){routeIndex++;if(routeIndex==routeFrames.size){routeSentAt=elapsed();diagnostics.log(LogLevel.INFO,"COMPANION","Route sent: $routeIndex fragments")};delay(35)}else{ok=false;diagnostics.log(LogLevel.WARN,"COMPANION","Route fragment $routeIndex: $result")}}}}
                }
                delay(850)
            }
        }
        val soundOutput=PhoneSoundOutput(context)
        videoSound.start({ble.session.value?.id}, {id->
            val prefs=VoiceBridgeSettings.prefs(context)
            VoiceConnection.preferred(voiceEndpoint.value?.takeIf{it.sessionId==id}?.host,prefs.getString("host", "").orEmpty(),prefs.getString("token", "").orEmpty())
        }, {VoiceBridgeSettings.prefs(context).getString("token", "").orEmpty()})
        scope.launch {
            var lastSession:Long?=null
            var applied:CockpitSound.Config?=null
            while(isActive){
                val id=ble.session.value?.id
                if(id!=lastSession){CockpitSound.current=null;applied=null;soundOutput.suspendOutput();lastSession=id}
                if(id!=null){
                    val prefs=VoiceBridgeSettings.prefs(context)
                    val key=prefs.getString("token", "").orEmpty()
                    val discovered=voiceEndpoint.value?.takeIf{it.sessionId==id}?.host
                    val saved=prefs.getString("host", "").orEmpty()
                    val host=VoiceConnection.preferred(discovered,saved,key)
                    if(host!=null){
                        val config=kotlinx.coroutines.withContext(Dispatchers.IO){val permit={ble.session.value?.id==id}
                            CockpitSound.poll(context,host,key,permit) ?: if(CockpitSound.wireLock.isLocked) null else runCatching {
                                val alternate=VoiceConnection.resolve(context,discovered,saved,key)
                                CockpitSound.poll(context,alternate,key,permit)
                            }.getOrNull()}
                        if(config!=null&&ble.session.value?.id==id){
                            if(applied?.media!=config.media)music.setVolume(config.media/100f)
                            if(applied?.call!=config.call)soundOutput.callVolume(config.call)
                            if(applied!=config)android.util.Log.i("CHEYON","Sound preferences received: $config")
                            applied=config
                        }
                    }
                }
                delay(800)
            }
        }
        scope.launch {
            while(isActive){
                AudioPriority.music=music.player.playWhenReady
                music.setNavigationDuck(AudioPriority.navigation)
                if(ble.session.value==null)soundOutput.suspendOutput()
                else soundOutput.navigation(CockpitSound.current,activeSnapshot.value,navigation.route.value)
                delay(250)
            }
        }
        scope.launch { ble.session.collect { s -> if(s==null)voiceQuery.value=null } }
        scope.launch { activeSnapshot.collect { transmitter.update(it) } }
        scope.launch {
            combine(settings, ble.connection) { _, link -> link.state.isConnected }
                .collect { transmitter.setEnabled(it) }
        }
        scope.launch { settings.collect { s -> if (s != null) ble.autoReconnectEnabled = s.autoReconnect } }
        scope.launch {
            while(isActive){
                val id=ble.session.value?.id
                if(id==null)voiceEndpoint.value=null
                else {
                    val host=ble.readVoiceEndpoint()
                    if(ble.session.value?.id==id){
                        if(host!=null)voiceEndpoint.value=VoiceEndpoint(id,host)
                        else if(voiceEndpoint.value?.sessionId!=id)voiceEndpoint.value=null
                    }else voiceEndpoint.value=null
                }
                delay(5000)
            }
        }

    }

    private fun asciiRoad(value: String?): String? {
        if(value.isNullOrBlank())return value
        if(android.os.Build.VERSION.SDK_INT>=29) return runCatching {
            android.icu.text.Transliterator.getInstance("Any-Latin; Latin-ASCII").transliterate(value)
        }.getOrDefault(value)
        return value
    }

    fun setBenchTest(enabled: Boolean) {
        _benchTest.value = enabled
        diagnostics.log(LogLevel.WARN, "BENCH", if (enabled) "Bench-test transmission ENABLED by user" else "Bench-test transmission disabled")
    }

    fun stopNavigation() {
        transmitter.stopNavigation()
        navigation.stop()
        simulator.stop()
    }
}
