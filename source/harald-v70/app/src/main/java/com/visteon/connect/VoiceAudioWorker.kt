package com.visteon.connect

import android.Manifest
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

/** V55 Bluetooth-only routing and half-duplex audio, owned by the foreground service. */
class VoiceAudioWorker(private val context:android.content.Context, private val permitted:()->Boolean, private val report:(String)->Unit) {
    @Volatile private var cancelled=false
    @Volatile private var settingsReady=false
    private val active:Boolean get()=permitted() && (!settingsReady || CockpitSound.current?.enabled == true)
    private val uiEvents=java.util.concurrent.Executors.newSingleThreadExecutor()
        @Volatile private var socket:Socket?=null
    private val manager=context.getSystemService(AudioManager::class.java)
    private fun say(s:String)=report(s)
    fun stop(){cancelled=true;runCatching{socket?.close()};uiEvents.shutdownNow()}
    companion object { private val owner=java.util.concurrent.atomic.AtomicBoolean(false); fun inUse()=owner.get() }
    private var events=false
    private var host="";private var token=""
    private var stage="connection"
    fun test(h:String,key:String):String = String(exchange(h,key,ByteArray(0),true,3500),Charsets.UTF_8)
    private fun event(name:String){
        if(!events || cancelled || !permitted())return
        try{VoiceConnection.request(context,host,token,VoiceWire.event(name),1800)}
        catch(e:Exception){android.util.Log.w("CHEYON","Display event $name: ${VoiceWire.describe(e)}")}
    }
    fun run(h:String,key:String,continuous:Boolean=true){
        if(!owner.compareAndSet(false,true))throw IOException("Another Bluetooth audio session is still active. Stop listening first.")
        val oldMode=runCatching{manager.mode}.getOrDefault(AudioManager.MODE_NORMAL)
        host=h;token=key
        try{
            stage="connection test"
            if(oldMode!=AudioManager.MODE_NORMAL)throw IOException("Phone call or another communication session active")
            if(Build.VERSION.SDK_INT<31)throw IOException("Android 12 or newer required")
            if(!active||cancelled)return
            val ready=test(h,key)
            if(!ready.startsWith("CHEYON"))throw IOException("Unexpected voice server")
            events=ready.startsWith("CHEYON V58") || ready.startsWith("CHEYON V59")
            if(ready.startsWith("CHEYON V59")){
                stage="CHEYON enable check"
                val config=refreshSettings(h,key) ?: return
                if(!permitted()||cancelled)return
                settingsReady=true
                android.util.Log.i("CHEYON","Verified voice enabled=${config.enabled}, speech=${config.speech}")
                if(!config.enabled)throw IOException("CHEYON is disabled on infotainment. Switch it on first.")
            }
            stage="Bluetooth microphone route"
            val selected=manager.availableCommunicationDevices.firstOrNull{bt(it)}?:throw IOException("Connect Bluetooth speaker with call audio enabled")
            do {
                if(settingsReady && !CockpitSound.fresh()){
                    stage="refresh CHEYON settings"
                    val latest=runCatching{refreshSettings(h,key)}.getOrNull()
                    if(latest==null){Thread.sleep(300);continue}
                    if(!permitted()||cancelled)break
                    if(!latest.enabled){say("CHEYON disabled on infotainment; waiting for ON");break}
                }
                if(AudioPriority.blocksVoice()){
                    releaseRoute(oldMode)
                    if(!continuous){say("Pause music or video and wait for navigation to finish, then try again.");break}
                    say("Hands-free paused during media or navigation")
                    Thread.sleep(200);continue
                }
                val navGeneration=AudioPriority.navGeneration
                stage="Bluetooth microphone route";AudioPriority.voiceRoute=true;ensureCommunication(selected)
                say("Listening on Bluetooth mic");postEvent("listening")
                stage="microphone capture";val pcm=capture()
                releaseRoute(oldMode)
                if(AudioPriority.blocksVoice()||navGeneration!=AudioPriority.navGeneration){postEvent("idle");continue}
                if(!active||cancelled)break
                if(pcm.isEmpty()){postEvent("idle");if(!continuous)say("No speech detected. Try again.");continue}
                say("Processing on Raspberry Pi")
                stage="waiting for Pi audio response";val wav=exchange(h,key,pcm,continuous)
                if(!active||cancelled)break
                if(settingsReady&&!CockpitSound.fresh()){
                    val config=runCatching{refreshSettings(h,key)}.getOrNull()
                    if(config?.enabled!=true){postEvent("idle");continue}
                }
                if(wav.isNotEmpty()&&!AudioPriority.blocksVoice()&&navGeneration==AudioPriority.navGeneration){
                    stage="Bluetooth playback";AudioPriority.voiceRoute=true
                    try{playback(wav,selected)}finally{releaseRoute(oldMode)}
                    Thread.sleep(350) // allow residual speaker audio to decay before recording
                    postEvent("idle");if(!continuous)say("Ready for another question.")
                }else{postEvent("idle");if(!continuous)say("No speech recognized. Try again.")}
            }while(continuous&&active&&!cancelled)
        }catch(e:Exception){
            postEvent("error")
            android.util.Log.e("CHEYON","$stage: ${VoiceWire.describe(e)}",e)
            throw IOException("$stage: ${VoiceWire.describe(e)}",e)
        }finally{
            if(AudioPriority.voiceRoute)releaseRoute(oldMode)
            uiEvents.shutdownNow();owner.set(false)
        }
    }
    private fun releaseRoute(oldMode:Int){
        if(!AudioPriority.voiceRoute)return
        if(Build.VERSION.SDK_INT>=31)runCatching{manager.clearCommunicationDevice()}
        runCatching{manager.mode=oldMode};AudioPriority.voiceRoute=false
    }
    private fun bt(d:AudioDeviceInfo?):Boolean = d != null && (d.type==AudioDeviceInfo.TYPE_BLUETOOTH_SCO || (Build.VERSION.SDK_INT>=31 && d.type==AudioDeviceInfo.TYPE_BLE_HEADSET))
    @Suppress("MissingPermission")
    private fun capture():ByteArray{
        val rate=16000;val size=AudioRecord.getMinBufferSize(rate,AudioFormat.CHANNEL_IN_MONO,AudioFormat.ENCODING_PCM_16BIT)
        if(size<=0)throw IOException("16 kHz recording not supported")
        val rec=AudioRecord(MediaRecorder.AudioSource.VOICE_COMMUNICATION,rate,AudioFormat.CHANNEL_IN_MONO,AudioFormat.ENCODING_PCM_16BIT,maxOf(size,3200)*2)
        var echo:android.media.audiofx.AcousticEchoCanceler?=null
        try{
            if(rec.state!=AudioRecord.STATE_INITIALIZED)throw IOException("Microphone initialization failed")
            echo=runCatching{if(android.media.audiofx.AcousticEchoCanceler.isAvailable())android.media.audiofx.AcousticEchoCanceler.create(rec.audioSessionId)?.apply{enabled=true}else null}.getOrNull()
            rec.startRecording()
            val until=System.currentTimeMillis()+2000
            while(active && !cancelled && !bt(rec.routedDevice) && System.currentTimeMillis()<until){if(AudioPriority.blocksVoice())return ByteArray(0);Thread.sleep(50)}
            if(!bt(rec.routedDevice))throw IOException("Bluetooth microphone not routed; refusing phone mic fallback")
            // 100 ms frames; retain 300 ms preroll, stop after 1 s silence or 8 s audio.
            val out=ByteArrayOutputStream(); val buf=ShortArray(1600)
            val pre=java.util.ArrayDeque<ByteArray>()
            var started=false;var quiet=0;var speechFrames=0
            val deadline=System.currentTimeMillis()+12000
            while(active && !cancelled && System.currentTimeMillis()<deadline && out.size()<256000){
                if(AudioPriority.blocksVoice())return ByteArray(0)
                val n=rec.read(buf,0,buf.size,AudioRecord.READ_BLOCKING)
                if(n<=0 || !bt(rec.routedDevice))throw IOException("Bluetooth microphone disconnected")
                val frame=ByteArray(n*2);var energy=0.0
                for(i in 0 until n){val v=buf[i].toInt();energy+=v.toDouble()*v;frame[i*2]=v.toByte();frame[i*2+1]=(v shr 8).toByte()}
                val voiced=kotlin.math.sqrt(energy/n)>300.0
                if(!started){
                    pre.addLast(frame);while(pre.size>3)pre.removeFirst()
                    speechFrames=if(voiced)speechFrames+1 else 0
                    if(speechFrames>=2){started=true;for(f in pre)out.write(f);pre.clear()}
                } else {
                    val take=minOf(frame.size,256000-out.size());out.write(frame,0,take)
                    quiet=if(voiced)0 else quiet+n
                    if(quiet>=8000)break
                }
            }
            if(!active || cancelled)throw IOException("Recording stopped or CHEYON disabled")
            return if(started && out.size()>=3200)out.toByteArray() else ByteArray(0)
        }finally{runCatching{rec.stop()};runCatching{echo?.release()};rec.release()}
    }
    private fun refreshSettings(h:String,key:String):CockpitSound.Config? =
        CockpitSound.poll(context,h,key){permitted()&&!cancelled}
            ?: throw IOException("Cannot read CHEYON sound settings")
    private fun exchange(h:String,key:String,pcm:ByteArray,continuous:Boolean,timeout:Int=90000):ByteArray{
        val lock=CockpitSound.wireLock
        if(!lock.tryLock(3500,java.util.concurrent.TimeUnit.MILLISECONDS))throw IOException("Audio bridge busy")
        try{return VoiceConnection.socket(context).use{s ->
            socket=s
            try{
                s.connect(InetSocketAddress(h,8095),2500);s.soTimeout=timeout;s.tcpNoDelay=true
                return VoiceWire.exchange(s.getInputStream(),s.getOutputStream(),key,pcm,continuous)
            }finally{socket=null}
        }}finally{lock.unlock()}
    }
    private fun sameOutput(actual: AudioDeviceInfo?, expected: AudioDeviceInfo): Boolean =
        bt(actual) && actual != null && (actual.id == expected.id ||
            (actual.type == expected.type && expected.address.isNotBlank() && actual.address == expected.address))

    @Suppress("MissingPermission")
    private fun ensureCommunication(expected: AudioDeviceInfo): AudioDeviceInfo {
        if(Build.VERSION.SDK_INT<31) throw IOException("Android 12 or newer required")
        manager.mode=AudioManager.MODE_IN_COMMUNICATION
        for(attempt in 0..1){
            if(!active || cancelled || AudioPriority.blocksVoice())throw IOException("Listening stopped or yielding to higher priority audio")
            val dev=manager.availableCommunicationDevices.firstOrNull{sameOutput(it,expected)}
                ?: throw IOException("Bluetooth call-audio device disconnected. Reconnect the speaker.")
            if(attempt==1)manager.clearCommunicationDevice()
            if(manager.setCommunicationDevice(dev)){
                val until=android.os.SystemClock.elapsedRealtime()+4000
                while(active && !cancelled && android.os.SystemClock.elapsedRealtime()<until){
                    if(AudioPriority.blocksVoice())throw IOException("Yielding Bluetooth call route")
                    if(sameOutput(manager.communicationDevice,dev))return dev
                    Thread.sleep(50)
                }
            }
        }
        throw IOException("Bluetooth communication route not ready. Enable call audio and reconnect speaker.")
    }

    // Never wait for a display network round trip while the audio track is running.
    private fun postEvent(name:String){
        if(events&&!cancelled&&permitted())runCatching{uiEvents.submit{event(name)}}
    }
    private fun playbackEvent(){postEvent("playing")}
    private fun playback(wav:ByteArray, expected:AudioDeviceInfo, navVolume:Int?=null){
        if(wav.size<44 || String(wav,0,4,Charsets.US_ASCII)!="RIFF" || String(wav,36,4,Charsets.US_ASCII)!="data")throw IOException("Invalid WAV")
        val hdr=ByteBuffer.wrap(wav).order(ByteOrder.LITTLE_ENDIAN)
        val sourceRate=hdr.getInt(24);val len=hdr.getInt(40)
        if(hdr.getShort(20).toInt()!=1 || hdr.getShort(22).toInt()!=1 || hdr.getShort(34).toInt()!=16 || sourceRate !in 8000..48000 || len<=0 || len>wav.size-44 || len%2!=0)throw IOException("Unsupported WAV")
        val source=ShortArray(len/2){i->hdr.getShort(44+i*2)}
        // Reopen the call route after AudioRecord was released and inference finished.
        // Try standard narrow/wideband SCO rates if the first track cannot route.
        val rates=if(expected.type==AudioDeviceInfo.TYPE_BLUETOOTH_SCO) listOf(16000,8000) else listOf(sourceRate,16000,8000).distinct()
        var last="No compatible playback track"
        // Prefer the previously working HFP/SCO route. A2DP fallback is allowed
        // only for an output with the exact Bluetooth address of the microphone device.
        val callCandidates=rates.map{Pair(it,false)}
        val mediaCandidate=listOf(Pair(sourceRate,true))
        val preferMedia=VoiceBridgeSettings.prefs(context).getBoolean("prefer_media_reply",false)
        val candidates=if(preferMedia)mediaCandidate+callCandidates else callCandidates+mediaCandidate
        for((rate,mediaRoute) in candidates){
            if(AudioPriority.blocksVoice())return
                if(!active || cancelled)throw IOException("Playback cancelled")
            val dev=try {
                if(!mediaRoute)ensureCommunication(expected) else {
                    if(expected.address.isBlank()||expected.address=="00:00:00:00:00:00"||expected.address=="02:00:00:00:00:00")throw IOException("Cannot identify matching Bluetooth media output")
                    manager.clearCommunicationDevice();manager.mode=AudioManager.MODE_NORMAL
                    manager.getDevices(AudioManager.GET_DEVICES_OUTPUTS).firstOrNull{
                        it.type==AudioDeviceInfo.TYPE_BLUETOOTH_A2DP && it.address.equals(expected.address,ignoreCase=true)
                    } ?: throw IOException("No matching Bluetooth media output")
                }
            }catch(e:Exception){last=VoiceWire.describe(e);continue}
            fun routed(actual:AudioDeviceInfo?):Boolean = if(mediaRoute) actual!=null && actual.type==dev.type && (actual.id==dev.id || (dev.address.isNotBlank()&&actual.address.equals(dev.address,ignoreCase=true))) else sameOutput(actual,dev)
            val min=AudioTrack.getMinBufferSize(rate,AudioFormat.CHANNEL_OUT_MONO,AudioFormat.ENCODING_PCM_16BIT)
            if(min<=0){last="Unsupported playback sample rate $rate";continue}
            val samples=VoicePcm.resample(source,sourceRate,rate)
            var track:AudioTrack?=null
            var speechQueued=false
            try{
                val t=AudioTrack.Builder().setAudioAttributes(AudioAttributes.Builder().setUsage(if(mediaRoute)AudioAttributes.USAGE_MEDIA else AudioAttributes.USAGE_VOICE_COMMUNICATION).setContentType(AudioAttributes.CONTENT_TYPE_SPEECH).build()).setAudioFormat(AudioFormat.Builder().setSampleRate(rate).setChannelMask(AudioFormat.CHANNEL_OUT_MONO).setEncoding(AudioFormat.ENCODING_PCM_16BIT).build()).setTransferMode(AudioTrack.MODE_STREAM).setBufferSizeInBytes(maxOf(4096,min)).build()
                track=t
                if(t.state!=AudioTrack.STATE_INITIALIZED)throw IOException("AudioTrack initialization failed at $rate Hz")
                if(!t.setPreferredDevice(dev))throw IOException("Bluetooth output preference rejected")
                t.setVolume((navVolume ?: CockpitSound.current?.speech ?: 80)/100f)
                t.play()
                // Prime with silence only. Keep feeding silence until actual routing is confirmed.
                val silence=ShortArray(rate/20)
                var primed=0
                val deadline=android.os.SystemClock.elapsedRealtime()+4000
                while(active && !cancelled && android.os.SystemClock.elapsedRealtime()<deadline){
                    if(AudioPriority.blocksVoice())return
                    val n=t.write(silence,0,silence.size,AudioTrack.WRITE_NON_BLOCKING)
                    if(n<0)throw IOException("Bluetooth output warmup failed: $n")
                    primed+=n
                    if(routed(t.routedDevice) && primed>0)break
                    Thread.sleep(30)
                }
                if(AudioPriority.blocksVoice())return
                if(!active || cancelled)throw IOException("Playback cancelled")
                if(primed<=0)throw IOException("Bluetooth output did not accept warmup samples")
                if(!routed(t.routedDevice))throw IOException("Bluetooth playback route unavailable at $rate Hz (actual type=${t.routedDevice?.type ?: -1})")
                say("Playing CHEYON response through Bluetooth ${if(mediaRoute) "media" else "call"} audio ($rate Hz)…")
                android.util.Log.i("CHEYON","Playback route=${dev.type} rate=$rate gain=${CockpitSound.current?.speech ?: 80} frames=${samples.size}")
                playbackEvent()
                var offset=0
                var progress=android.os.SystemClock.elapsedRealtime()
                while(active && !cancelled && offset<samples.size){
                    if(AudioPriority.blocksVoice())return
                    if(!routed(t.routedDevice))throw IOException("Bluetooth speaker disconnected during response")
                    t.setVolume((navVolume ?: CockpitSound.current?.speech ?: 80)/100f)
                    val n=t.write(samples,offset,minOf(1024,samples.size-offset),AudioTrack.WRITE_NON_BLOCKING)
                    if(n<0)throw IOException("Playback failed: $n")
                    if(n>0){speechQueued=true;offset+=n;progress=android.os.SystemClock.elapsedRealtime()}
                    else {if(android.os.SystemClock.elapsedRealtime()-progress>3000)throw IOException("Bluetooth playback stalled");Thread.sleep(20)}
                }
                if(AudioPriority.blocksVoice())return
                if(!active || cancelled)throw IOException("Playback cancelled")
                val until=android.os.SystemClock.elapsedRealtime()+maxOf(5000L,1000L*(primed+samples.size)/rate+2000L)
                while(active && !cancelled && t.playbackHeadPosition<primed+samples.size && android.os.SystemClock.elapsedRealtime()<until){
                    if(AudioPriority.blocksVoice())return
                    if(!routed(t.routedDevice))throw IOException("Bluetooth speaker disconnected during response")
                    Thread.sleep(30)
                }
                if(AudioPriority.blocksVoice())return
                if(!active || cancelled)throw IOException("Playback cancelled")
                if(t.playbackHeadPosition<primed+samples.size)throw IOException("Bluetooth playback did not finish (played ${t.playbackHeadPosition}, queued ${primed+samples.size})")
                android.util.Log.i("CHEYON","Playback complete")
                return
            }catch(e:Exception){
                last=VoiceWire.describe(e)
                if(speechQueued || cancelled || !active)throw e
            }finally{track?.let{runCatching{it.pause()};runCatching{it.flush()};runCatching{it.release()}}}
        }
        throw IOException("$last. Check speaker call audio; phone speaker fallback disabled.")
    }
}
