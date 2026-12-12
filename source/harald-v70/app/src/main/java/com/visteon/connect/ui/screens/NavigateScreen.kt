package com.visteon.connect.ui.screens

import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import androidx.compose.ui.viewinterop.AndroidView
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.LifecycleEventObserver
import androidx.lifecycle.compose.LocalLifecycleOwner
import com.visteon.connect.AppContainer
import com.visteon.connect.core.permissions.AppPermissions
import com.visteon.connect.data.navigation.*
import com.visteon.connect.data.settings.AppSettings
import com.visteon.connect.domain.model.*
import kotlinx.coroutines.launch
import org.maplibre.android.MapLibre
import org.maplibre.android.maps.MapView
import org.maplibre.android.maps.Style
import org.maplibre.android.geometry.LatLng
import org.maplibre.android.camera.CameraUpdateFactory
import org.maplibre.android.style.sources.GeoJsonSource
import org.maplibre.android.style.layers.LineLayer
import org.maplibre.android.style.layers.SymbolLayer
import org.maplibre.android.style.layers.PropertyFactory.*
import org.json.JSONObject
import org.json.JSONArray
import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.Paint
import android.graphics.Path

@Composable
fun NavigateScreen(container: AppContainer, settings: AppSettings) {
    val nav=container.navigation; val position by nav.position.collectAsStateWithLifecycle(); val route by nav.route.collectAsStateWithLifecycle(); val bearing by nav.bearing.collectAsStateWithLifecycle(); val snapshot by nav.snapshot.collectAsStateWithLifecycle(); val message by nav.message.collectAsStateWithLifecycle(); val context=LocalContext.current; val scope=rememberCoroutineScope()
    val wheel by nav.wheelMode.collectAsStateWithLifecycle(); val start by nav.selectedStart.collectAsStateWithLifecycle(); val motion by nav.motionStatus.collectAsStateWithLifecycle()
    var voiceSelectionSession by remember { mutableStateOf<Long?>(null) }; var sourceQuery by remember { mutableStateOf("") }; var selectingStart by remember { mutableStateOf(false) }
    var query by remember { mutableStateOf("") }; var results by remember { mutableStateOf(emptyList<Destination>()) }; var status by remember { mutableStateOf("") }; var busy by remember { mutableStateOf(false) }; var follow by remember { mutableStateOf(true) }
    var pendingVoiceDestination by remember { mutableStateOf<String?>(null) }; var voiceSelectionDeadline by remember { mutableStateOf(0L) }
    fun voiceSelectionValid():Boolean = voiceSelectionSession==null || (container.voiceParked() && container.ble.session.value?.id==voiceSelectionSession && android.os.SystemClock.elapsedRealtime()<=voiceSelectionDeadline)
    val permissions=rememberLauncherForActivityResult(ActivityResultContracts.RequestMultiplePermissions()){ nav.startLocation() }
    LaunchedEffect(Unit){ if(!AppPermissions.hasAll(context, arrayOf(android.Manifest.permission.ACCESS_FINE_LOCATION))) permissions.launch(AppPermissions.location) else nav.startLocation() }
    val voiceQuery by container.voiceQuery.collectAsStateWithLifecycle()
    LaunchedEffect(voiceQuery){val q=voiceQuery?:return@LaunchedEffect;if(q.kind==33){
        if(!container.voiceParked()||container.ble.session.value?.id!=q.sessionId||android.os.SystemClock.elapsedRealtime()-q.received>60000){container.voiceQuery.value=null;return@LaunchedEffect}
        voiceSelectionSession=q.sessionId;voiceSelectionDeadline=q.received+60000;pendingVoiceDestination=null;results=emptyList();selectingStart=false
        val command=q.text
        if(command.equals("V64MAP",ignoreCase=true)){status="Map opened";voiceSelectionSession=null}
        else {
            val pair=command.takeIf{it.startsWith("V64FROM ",ignoreCase=true)}?.substring(8)?.split('|',limit=2)
            if(pair!=null && (pair.size!=2 || pair.any{it.isBlank()})){status="Invalid voice route"}
            else if(pair!=null && !wheel){status="Named start requires Wheel bench. Select it and repeat, or use current GPS with Navigate to."}
            else {
                selectingStart=pair!=null
                if(pair!=null){sourceQuery=pair[0].trim();query=pair[1].trim();pendingVoiceDestination=query}else query=command
                val searchText=if(selectingStart)sourceQuery else query
                busy=true;status=if(selectingStart)"Searching voice start…" else "Searching voice destination…"
                try{results=nav.search(searchText);status=if(results.isEmpty())"No places found" else if(selectingStart)"Confirm start while parked" else "Confirm destination while parked"}catch(e:kotlinx.coroutines.CancellationException){throw e}catch(e:Exception){status="Voice place search failed"}finally{busy=false}
            }
        }
        if(container.voiceQuery.value==q)container.voiceQuery.value=null
    }}
    Column(Modifier.fillMaxSize().statusBarsPadding().verticalScroll(rememberScrollState()).padding(16.dp),verticalArrangement=Arrangement.spacedBy(8.dp)) {
        Text("Navigate",style=MaterialTheme.typography.headlineMedium)
        Row(horizontalArrangement=Arrangement.spacedBy(8.dp)) {
            FilterChip(selected=wheel,onClick={pendingVoiceDestination=null;results=emptyList();voiceSelectionSession=null;container.stopNavigation();nav.setWheelMode(true)},label={Text("Wheel bench")})
            FilterChip(selected=!wheel,onClick={pendingVoiceDestination=null;results=emptyList();voiceSelectionSession=null;container.stopNavigation();nav.setWheelMode(false)},label={Text("Phone GPS")})
        }
        if(wheel) {
            Text("Bench simulation only — no GPS movement during the route",style=MaterialTheme.typography.labelSmall)
            OutlinedTextField(sourceQuery,{sourceQuery=it},label={Text("Start location (optional)")},singleLine=true,modifier=Modifier.fillMaxWidth())
            Row(horizontalArrangement=Arrangement.spacedBy(8.dp)) {
                OutlinedButton(enabled=!busy && sourceQuery.isNotBlank(),onClick={scope.launch{voiceSelectionSession=null;pendingVoiceDestination=null;busy=true;selectingStart=true;status="Searching start…";try{results=nav.search(sourceQuery);status=if(results.isEmpty())"No places found" else "Choose start"}catch(e:Exception){status="Search failed: ${e.message}"}finally{busy=false}}}){Text("Find start")}
                OutlinedButton(onClick={container.stopNavigation();nav.setStart(null);sourceQuery="";results=emptyList();status="";pendingVoiceDestination=null;voiceSelectionSession=null}){Text("Use GPS start")}
            }
            Text(start?.name ?: "Start: actual GPS fix",style=MaterialTheme.typography.bodySmall)
            Text(motion,style=MaterialTheme.typography.bodyMedium)
        }
        OutlinedTextField(query,{query=it},label={Text("Search destination")},singleLine=true,modifier=Modifier.fillMaxWidth())
        Row(horizontalArrangement=Arrangement.spacedBy(8.dp)){
            Button(enabled=!busy && query.isNotBlank(),onClick={scope.launch{voiceSelectionSession=null;pendingVoiceDestination=null;busy=true;selectingStart=false;status="Searching…";try{results=nav.search(query);status=if(results.isEmpty())"No places found" else "Choose destination"}catch(e:Exception){status="Search failed: ${e.message}"}finally{busy=false}}}){Text("Search")}
            OutlinedButton(onClick={permissions.launch(AppPermissions.location);nav.startLocation()}){Text("GPS")}
            OutlinedButton(onClick={follow=!follow}){Text(if(follow)"Follow on" else "Follow off")}
        }
        if(status.isNotBlank())Text(status)
        results.forEach { d -> TextButton(enabled=!busy && voiceSelectionValid(),onClick={
            if(!voiceSelectionValid())return@TextButton
            if(selectingStart && wheel){
                container.stopNavigation();nav.setStart(d);sourceQuery=d.name
                val target=pendingVoiceDestination;pendingVoiceDestination=null;results=emptyList();status=""
                if(target!=null){
                    selectingStart=false;busy=true;status="Searching voice destination…"
                    val sessionAtSearch=voiceSelectionSession;val deadlineAtSearch=voiceSelectionDeadline
                    scope.launch { try {
                        val found=nav.search(target)
                        if(voiceSelectionSession!=sessionAtSearch||voiceSelectionDeadline!=deadlineAtSearch)return@launch
                        if(voiceSelectionValid()){results=found;status=if(found.isEmpty())"No places found" else "Confirm destination while parked"}
                        else status="Voice request expired or vehicle not parked"
                    }catch(e:kotlinx.coroutines.CancellationException){throw e}catch(e:Exception){status="Voice destination search failed"}finally{busy=false} }
                }
            }else{nav.navigate(d);query=d.name;results=emptyList();status="";voiceSelectionSession=null;pendingVoiceDestination=null}
        }){Text(d.name)} }
        RouteMap(position,route,bearing,follow,Modifier.fillMaxWidth().height(350.dp))
        Text("© OpenStreetMap contributors • OpenFreeMap • Valhalla",style=MaterialTheme.typography.labelSmall)
        Text(message,style=MaterialTheme.typography.titleLarge)
        snapshot?.let { Text("Next: ${formatDistance(it.distanceToNextTurnM)}  •  Remaining: ${formatDistance(it.remainingDistanceM)}  •  ${formatDuration(it.remainingTimeS)}") }
        if(position==null) Text(if(wheel) "Search a start location or enable precise GPS." else "Waiting for an accurate GPS fix. Enable precise location and go outdoors.")
        Row(horizontalArrangement=Arrangement.spacedBy(8.dp)){ Button(onClick={container.stopNavigation()}){Text("Stop guidance")}; Text("Keep Harald open during navigation",style=MaterialTheme.typography.bodySmall) }
    }
}
@Composable
private fun RouteMap(position:Geo?,route:LiveRoute?,bearing:Float,follow:Boolean,modifier:Modifier){
    val context=LocalContext.current; val owner=LocalLifecycleOwner.current
    val view=remember { MapLibre.getInstance(context); MapView(context).apply{onCreate(null)} }
    var map by remember { mutableStateOf<org.maplibre.android.maps.MapLibreMap?>(null) }; var style by remember { mutableStateOf<Style?>(null) }
    DisposableEffect(view,owner){
        var disposed = false; var started = false; var resumed = false
        fun start() { if (!started) { view.onStart(); started=true } }
        fun resume() { start(); if (!resumed) { view.onResume(); resumed=true } }
        fun pause() { if (resumed) { view.onPause(); resumed=false } }
        fun stop() { pause(); if (started) { view.onStop(); started=false } }
        val observer=LifecycleEventObserver { _,event -> when(event){Lifecycle.Event.ON_START->start();Lifecycle.Event.ON_RESUME->resume();Lifecycle.Event.ON_PAUSE->pause();Lifecycle.Event.ON_STOP->stop();else->Unit} }
        owner.lifecycle.addObserver(observer)
        view.getMapAsync { m -> if (!disposed) { map=m; m.setStyle(Style.Builder().fromUri("https://tiles.openfreemap.org/styles/liberty")){ s ->
            if (!disposed) { s.addSource(GeoJsonSource("route",emptyGeoJson()))
            s.addLayer(LineLayer("route-line","route").withProperties(lineColor("#178CFF"),lineWidth(6f)))
            val bitmap=Bitmap.createBitmap(64,64,Bitmap.Config.ARGB_8888); val c=Canvas(bitmap); val paint=Paint(Paint.ANTI_ALIAS_FLAG).apply{color=android.graphics.Color.rgb(15,105,235);this.style=Paint.Style.FILL}; val path=Path().apply{moveTo(32f,3f);lineTo(55f,54f);lineTo(32f,44f);lineTo(9f,54f);close()};c.drawPath(path,paint);paint.color=android.graphics.Color.WHITE;paint.style=Paint.Style.STROKE;paint.strokeWidth=3f;c.drawPath(path,paint)
            s.addImage("car-marker",bitmap);s.addSource(GeoJsonSource("vehicle",emptyGeoJson()));s.addLayer(SymbolLayer("vehicle-marker","vehicle").withProperties(iconImage("car-marker"),iconSize(0.8f),iconAllowOverlap(true),iconIgnorePlacement(true)));style=s
        } } } }
        onDispose{disposed=true;owner.lifecycle.removeObserver(observer);stop();view.onDestroy()}
    }
    LaunchedEffect(style,route){style?.getSourceAs<GeoJsonSource>("route")?.setGeoJson(if(route==null)emptyGeoJson() else featureJson("LineString", JSONArray().apply { route.points.forEach { put(JSONArray().put(it.lon).put(it.lat)) } }))}
    LaunchedEffect(style,position,bearing,follow){val s=style?:return@LaunchedEffect;s.getSourceAs<GeoJsonSource>("vehicle")?.setGeoJson(if(position==null)emptyGeoJson() else featureJson("Point", JSONArray().put(position.lon).put(position.lat)));s.getLayerAs<SymbolLayer>("vehicle-marker")?.setProperties(iconRotate(bearing));if(follow&&position!=null)map?.moveCamera(CameraUpdateFactory.newLatLngZoom(LatLng(position.lat,position.lon),16.0))}
    AndroidView(factory={view},modifier=modifier)
}

private fun emptyGeoJson() = """{"type":"FeatureCollection","features":[]}"""
private fun featureJson(type:String, coordinates:JSONArray):String = JSONObject().put("type","FeatureCollection").put("features", JSONArray().put(JSONObject().put("type","Feature").put("properties",JSONObject()).put("geometry",JSONObject().put("type",type).put("coordinates",coordinates)))).toString()
