package com.visteon.connect

import android.content.Context
import android.media.AudioManager
import android.media.AudioAttributes
import android.media.AudioDeviceInfo
import android.os.Bundle
import android.os.SystemClock
import android.os.Handler
import android.os.Looper
import android.speech.tts.TextToSpeech
import android.speech.tts.UtteranceProgressListener
import com.visteon.connect.domain.model.NavigationSnapshot
import kotlin.math.roundToInt

/** Phone-local navigation speech; never waits for the Pi's inference or socket. */
class PhoneSoundOutput(private val context:Context){
    private var tts:TextToSpeech?=null
    private var ready=false
    private var routeRef:Any?=null
    private val planner=NavigationPromptPlanner()
    private val handler=Handler(Looper.getMainLooper())
    private var currentId:String?=null
    private var started=0L
    private var queued:NavigationSpeech.Prompt?=null
    private var yieldAt=0L
    private val manager=context.getSystemService(AudioManager::class.java)
    private fun finish(id:String?){if(id==currentId){currentId=null;started=0;AudioPriority.endNavigation()}}
    fun suspendOutput(){NavigationSpeech.clear();queued=null;currentId=null;tts?.stop();AudioPriority.endNavigation()}
    fun reset(){routeRef=null;planner.reset();suspendOutput()}
    fun callVolume(percent:Int){
        try {
            if(manager.isVolumeFixed)return
            val stream=AudioManager.STREAM_VOICE_CALL
            val min=if(android.os.Build.VERSION.SDK_INT>=28)manager.getStreamMinVolume(stream) else 1
            val max=manager.getStreamMaxVolume(stream)
            manager.setStreamVolume(stream,(min+(max-min)*percent/100f).roundToInt().coerceIn(min,max),0)
        }catch(e:Exception){android.util.Log.w("CHEYON","Call volume unavailable: ${e.javaClass.simpleName}")}
    }
    private fun initialize(){
        if(tts!=null)return
        tts=TextToSpeech(context){status->handler.post{
            val engine=tts ?: return@post
            if(status==TextToSpeech.SUCCESS){
                val voice=engine.voices?.firstOrNull{!it.isNetworkConnectionRequired&&it.locale.language=="en"&&!it.features.orEmpty().contains("notInstalled")}
                if(voice!=null&&engine.setVoice(voice)==TextToSpeech.SUCCESS){
                    engine.setAudioAttributes(AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_ASSISTANCE_NAVIGATION_GUIDANCE).setContentType(AudioAttributes.CONTENT_TYPE_SPEECH).build())
                    engine.setOnUtteranceProgressListener(object:UtteranceProgressListener(){
                        override fun onStart(utteranceId:String?){}
                        override fun onDone(utteranceId:String?){handler.post{finish(utteranceId)}}
                        @Deprecated("Legacy Android callback") override fun onError(utteranceId:String?){handler.post{finish(utteranceId)}}
                        override fun onStop(utteranceId:String?,interrupted:Boolean){handler.post{finish(utteranceId)}}
                    });ready=true
                }
            }
            if(!ready)android.util.Log.w("CHEYON","Install offline English TTS voice for navigation prompts")
        }}
    }
    fun navigation(config:CockpitSound.Config?,n:NavigationSnapshot?,route:Any?){
        if(route==null){reset();return}
        if(route!==routeRef){reset();routeRef=route}
        // Allow last confirmed volume during bounded AI inference; fresh route and BLE still required.
        if(config==null||config.navigation==0||!CockpitSound.navUsable()){suspendOutput();return}
        val now=SystemClock.elapsedRealtime()
        if(n==null||now-n.capturedAtElapsedMs !in 0L..2500L){suspendOutput();return}
        val connected=manager.getDevices(AudioManager.GET_DEVICES_OUTPUTS).any{it.type==AudioDeviceInfo.TYPE_BLUETOOTH_A2DP||(android.os.Build.VERSION.SDK_INT>=31&&it.type==AudioDeviceInfo.TYPE_BLE_HEADSET)}
        if(!connected){suspendOutput();return}
        initialize()
        planner.update(n,now)?.let{NavigationSpeech.offer(it,config.navigation,now)}
        if(!ready)return
        if(currentId!=null&&now-started>15000){tts?.stop();finish(currentId)}
        NavigationSpeech.take(now)?.let{
            queued=it;yieldAt=now;AudioPriority.beginNavigation()
            if(currentId!=null){currentId=null;tts?.stop()}
        }
        val p=queued ?: return
        if(!NavigationSpeech.valid(p,now)){queued=null;AudioPriority.endNavigation();return}
        // Abort recording/reply first; let Android release the call audio profile.
        if(AudioPriority.voiceRoute||manager.mode!=AudioManager.MODE_NORMAL||now-yieldAt<250)return
        queued=null;val id="nav-$now";currentId=id;started=now
        val params=Bundle().apply{putFloat(TextToSpeech.Engine.KEY_PARAM_VOLUME,p.volume/100f)}
        if(tts?.speak(p.text,TextToSpeech.QUEUE_FLUSH,params,id)!=TextToSpeech.SUCCESS)finish(id)
    }
}
