package com.visteon.connect

import android.Manifest
import androidx.lifecycle.lifecycleScope
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.repeatOnLifecycle
import kotlinx.coroutines.launch
import kotlinx.coroutines.delay
import kotlinx.coroutines.isActive
import kotlinx.coroutines.flow.collect
import androidx.activity.ComponentActivity
import androidx.activity.enableEdgeToEdge
import androidx.core.view.ViewCompat
import androidx.core.view.WindowInsetsCompat
import androidx.core.view.WindowCompat
import android.content.pm.PackageManager
import android.media.*
import android.os.Build
import android.os.Bundle
import android.view.WindowManager
import android.widget.*
import java.io.*
import java.net.InetSocketAddress
import java.net.Socket
import java.nio.ByteBuffer
import java.nio.ByteOrder

/** Foreground, half-duplex, speech-triggered recording. No cloud or microphone fallback. */
class CheyonAudioActivity : ComponentActivity() {
    private lateinit var status: TextView
    private lateinit var talk: Button
    private lateinit var test: Button
    private lateinit var handsFree: Button
    private lateinit var stop: Button
    @Volatile private var cancelled = false
    @Volatile private var active = false
    @Volatile private var busy = false
    @Volatile private var worker: VoiceAudioWorker? = null
    private val manager by lazy { getSystemService(AudioManager::class.java) }
    private fun say(s: String) = runOnUiThread { if (!isFinishing) status.text = s }
    override fun onCreate(b: Bundle?) {
        super.onCreate(b)
        enableEdgeToEdge()
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON or WindowManager.LayoutParams.FLAG_SECURE)
        val pad=(20*resources.displayMetrics.density).toInt()
        val layout=LinearLayout(this).apply { orientation=LinearLayout.VERTICAL;setPadding(pad,pad,pad,pad) }
        fun label(s:String)=TextView(this).apply{text=s;textSize=17f;setPadding(0,8,0,12)}
        layout.addView(Button(this).apply{text="Back to HARALD";setOnClickListener{finish()}})
        layout.addView(label("CHEYON • Voice assistant").apply{textSize=24f})
        layout.addView(label("Speak into the Bluetooth speaker's microphone. Your phone only forwards the audio. Raspberry Pi recognizes your speech, generates the reply and sends it back to the same speaker."))
        test=Button(this).apply{text="Test connection";setOnClickListener{launch(false,false)}};layout.addView(test)
        handsFree=Button(this).apply{text="Enable hands-free auto connect";setOnClickListener{armBackground()}};layout.addView(handsFree)
        talk=Button(this).apply{text="Talk once using Bluetooth mic";setOnClickListener{launch(true,false)}};layout.addView(talk)
        stop=Button(this).apply{text="Stop listening";isEnabled=true;setOnClickListener{cancelled=true;worker?.stop();stopService(android.content.Intent(this@CheyonAudioActivity,CheyonVoiceService::class.java));say("Stopped listening")}};layout.addView(stop)
        val switchStatus=label(CockpitSound.status());layout.addView(switchStatus)
        layout.addView(CheckBox(this).apply{
            text="Prefer Bluetooth media audio for replies (same speaker only)"
            isChecked=VoiceBridgeSettings.prefs(this@CheyonAudioActivity).getBoolean("prefer_media_reply",false)
            setOnCheckedChangeListener{_,checked->VoiceBridgeSettings.prefs(this@CheyonAudioActivity).edit().putBoolean("prefer_media_reply",checked).apply()}
        })
        status=label("Pair speaker with call audio enabled. Set up the bridge once in Settings. Enable hands-free once while this app is visible, then approve BLE on CHEYON. You may close this page or lock the phone while the foreground notification remains. No wake word.");layout.addView(status)
        val scroll=ScrollView(this).apply{addView(layout)}
        ViewCompat.setOnApplyWindowInsetsListener(scroll){v,i ->
            val bars=i.getInsets(WindowInsetsCompat.Type.systemBars() or WindowInsetsCompat.Type.displayCutout() or WindowInsetsCompat.Type.ime())
            v.setPadding(bars.left,bars.top,bars.right,bars.bottom);i
        }
        setContentView(scroll)
        WindowCompat.getInsetsController(window,scroll).apply{isAppearanceLightStatusBars=false;isAppearanceLightNavigationBars=false}
        ViewCompat.requestApplyInsets(scroll)
        lifecycleScope.launch { repeatOnLifecycle(Lifecycle.State.STARTED) {
            launch { CheyonVoiceService.status.collect { message -> if(!busy) say(message) } }
            launch { while(isActive){switchStatus.text=CockpitSound.status();delay(500)} }
        }}
    }
    override fun onStart(){super.onStart();active=true}
    override fun onStop(){
        active=false;cancelled=true;worker?.stop()
        if (!isFinishing && !isChangingConfigurations) {
            (application as VisteonApp).container.stopNavigation()
            (application as VisteonApp).container.navigation.stopLocation()
        }
        super.onStop()
    }
    private fun bt(d:AudioDeviceInfo?):Boolean = d != null && (d.type==AudioDeviceInfo.TYPE_BLUETOOTH_SCO || (Build.VERSION.SDK_INT>=31 && d.type==AudioDeviceInfo.TYPE_BLE_HEADSET))
    private fun armBackground(){
        if(busy)return
        if(Build.VERSION.SDK_INT<31){say("Android 12 or newer required");return}
        val needed=mutableListOf(Manifest.permission.RECORD_AUDIO,Manifest.permission.BLUETOOTH_CONNECT)
        if(Build.VERSION.SDK_INT>=33)needed.add(Manifest.permission.POST_NOTIFICATIONS)
        val missing=needed.filter{checkSelfPermission(it)!=PackageManager.PERMISSION_GRANTED}
        if(missing.isNotEmpty()){requestPermissions(missing.toTypedArray(),23);say("Grant permissions, then enable hands-free again.");return}
        val key=VoiceBridgeSettings.prefs(this).getString("token", "")?:""
        if(!VoiceBridgeSettings.tokenValid(key)){say("Save the bridge token once in Settings.");return}
        try{androidx.core.content.ContextCompat.startForegroundService(this,android.content.Intent(this,CheyonVoiceService::class.java));say("Hands-free armed. Approve HARALD on CHEYON. Keep the notification active; no need to keep this page open.")}
        catch(e:Exception){say(e.message?:"Cannot start hands-free service")}
    }
    override fun onRequestPermissionsResult(requestCode:Int, permissions:Array<String>, grantResults:IntArray){
        super.onRequestPermissionsResult(requestCode,permissions,grantResults)
        if(requestCode==23 || requestCode==22){
            if(grantResults.isNotEmpty() && grantResults.all{it==PackageManager.PERMISSION_GRANTED}){
                if(requestCode==23)armBackground() else launch(true,false)
            }else say("Microphone, nearby device and requested notification permissions must be granted to enable this session.")
        }
    }
    private fun launch(record:Boolean, continuous:Boolean){
        if(CheyonVoiceService.armed){say("Stop background listening before manual testing.");return}
        if(busy)return
        if(record){
            if(Build.VERSION.SDK_INT<31){say("Bluetooth routing requires Android 12 or newer.");return}
            val needed=arrayOf(Manifest.permission.RECORD_AUDIO,Manifest.permission.BLUETOOTH_CONNECT).filter{checkSelfPermission(it)!=PackageManager.PERMISSION_GRANTED}
            if(needed.isNotEmpty()){requestPermissions(needed.toTypedArray(),22);say("Grant permissions, then start listening again.");return}
        }
        val prefs=VoiceBridgeSettings.prefs(this)
        val container=(application as VisteonApp).container
        val id=container.ble.session.value?.id
        val key=prefs.getString("token", "") ?: ""
        val discovered=container.voiceEndpoint.value?.takeIf{it.sessionId==id}?.host
        val saved=prefs.getString("host", "").orEmpty()
        if(record && id==null){say("Connect VISTEON-QNX and approve HARALD on CHEYON first.");return}
        if(VoiceConnection.candidates(discovered,saved,key).isEmpty()){say("Open HARALD Settings → CHEYON voice connection and save the Pi address and token once.");return}
        cancelled=false;busy=true;talk.isEnabled=false;test.isEnabled=false;handsFree.isEnabled=false;stop.isEnabled=true
        Thread {
            val w=VoiceAudioWorker(this,{active&&!cancelled&&(!record||container.ble.session.value?.id==id)},::say);worker=w
            try{
                if(!active||cancelled)return@Thread
                val h=VoiceConnection.resolve(this,discovered,saved,key)
                if(!active||cancelled)return@Thread
                if(!record)say(w.test(h,key)+" at $h:8095") else w.run(h,key,continuous)
            }catch(e:Exception){say(if(cancelled) "Listening stopped." else VoiceWire.describe(e))}
            finally{
                w.stop();worker=null;busy=false
                runOnUiThread{talk.isEnabled=true;test.isEnabled=true;handsFree.isEnabled=true;stop.isEnabled=true}
            }
        }.start()
    }
}
