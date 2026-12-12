package com.visteon.connect

import android.content.Context
import android.media.AudioAttributes
import android.media.AudioDeviceInfo
import android.media.AudioManager
import android.media.MediaPlayer
import android.os.Build
import android.os.SystemClock
import com.visteon.connect.data.music.MusicController
import kotlinx.coroutines.*
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.asStateFlow
import org.json.JSONObject
import java.io.File
import java.io.IOException
import java.io.RandomAccessFile

/** Main-thread playback, bounded authenticated cache IO. No BLE protocol changes. */
class VideoSoundController(private val context:Context, private val scope:CoroutineScope, private val music:MusicController) {
    data class Status(val session:Long,val id:Int,val epoch:Long,val position:Long,val duration:Long,val playing:Boolean,val document:Boolean,val bench:Boolean,val volume:Int,val age:Long,val received:Long) {
        fun fresh(now:Long=SystemClock.elapsedRealtime())=MediaWire.fresh(age,now-received)
    }
    private data class Asset(val id:Int,val size:Int,val hash:String,val offset:Long)
    private data class Cached(val asset:Asset,val file:File)
    private val _status=MutableStateFlow<Status?>(null)
    val status=_status.asStateFlow()
    private val _message=MutableStateFlow("Waiting for approved CHEYON connection")
    val message=_message.asStateFlow()
    private val audio=context.getSystemService(AudioManager::class.java)
    private val dir=File(context.cacheDir,"cheyon-v66-audio")
    private var player:MediaPlayer?=null
    private var loaded:Cached?=null
    private var prepared=false
    private var epoch=-1L
    private var lastSeek=0L
    private var routedSince=0L
    private var lastLog=""
    private var lastLogAt=0L
    private var seeking=false
    private var needsSync=true
    private fun report(msg:String){
        _message.value=msg
        val now=SystemClock.elapsedRealtime()
        if(msg!=lastLog && now-lastLogAt>=1000){android.util.Log.i("CHEYON_VIDEO",msg);lastLog=msg;lastLogAt=now}
    }
    private var assets=emptyList<Asset>()
    private val cached=mutableMapOf<Int,Cached>()
    private var session:Long?=null
    private var endpoint=""
    private var credentials=""
    private var lastManifest=0L
    private var retryAfter=0L
    fun documentAllowed(id:Long?):Boolean = status.value?.let{it.session==id&&it.fresh()&&it.document}==true
    private fun closePlayer(){
        player?.let{runCatching{it.setVolume(0f,0f)};runCatching{it.release()}}
        player=null;loaded=null;prepared=false;epoch=-1L;routedSince=0L;seeking=false;needsSync=true
    }
    private fun pause(){needsSync=true;player?.let{runCatching{it.setVolume(0f,0f);if(prepared&&it.isPlaying)it.pause()}}}
    private fun clear(){_status.value=null;AudioPriority.video=false;closePlayer();assets=emptyList();cached.clear();lastManifest=0;retryAfter=0}
    private fun request(host:String,key:String,op:String):ByteArray = VoiceConnection.request(context,host,key,MediaWire.request(op),1200, true)
    private fun readStatus(raw:ByteArray,sid:Long,started:Long,now:Long):Status {
        require(raw.size in 1..4096)
        val j=JSONObject(String(raw,Charsets.UTF_8));require(j.getInt("version")==66)
        val id=j.getInt("media_id");val pos=j.getLong("media_position_ms");val dur=j.getLong("media_duration_ms");val ep=j.getLong("media_epoch")
        val age=j.getLong("age_ms")+(now-started)
        require(id in 0..2&&pos in 0..86400000&&dur in 0..86400000&&ep>=0&&MediaWire.fresh(age,0))
        return Status(sid,id,ep,pos,dur,id!=0&&j.getBoolean("playing"),j.getBoolean("document_allowed"),j.getBoolean("bench"),j.getInt("volume").coerceIn(0,100),age,now)
    }
    private fun manifest(raw:ByteArray):List<Asset>{
        require(raw.size in 1..4096);val j=JSONObject(String(raw,Charsets.UTF_8))
        return (1..2).mapNotNull{id->j.optJSONObject(id.toString())?.let{a->
            val size=a.getInt("bytes");val hash=a.getString("sha256");val offset=a.getLong("offset_ms")
            require(a.getString("file")==if(id==1) "visteon_exploring_tech.mpg" else "life_at_visteon.mpg")
            require(size in 1..MediaWire.MAX_ASSET&&Regex("[a-f0-9]{64}").matches(hash)&&offset in -5000..5000)
            Asset(id,size,hash,offset)
        }}
    }
    /** One block per cycle, so status always gets another chance before the next block. */
    private fun cacheStep(host:String,key:String,a:Asset):Cached? {
        dir.mkdirs();val final=File(dir,"${a.hash}.m4a");val part=File(dir,"${a.hash}.part")
        if(final.isFile){if(final.length()==a.size.toLong()&&MediaWire.sha(final.readBytes())==a.hash)return Cached(a,final);final.delete()}
        if(part.length()>=a.size)part.delete()
        // Prefer the exact verified sidecars embedded by tools/embed_video_audio.py.
        val bundled=runCatching{context.assets.open("cheyon-audio/${a.id}.m4a").use{it.readBytes()}}.getOrNull()
        if(bundled!=null && bundled.size==a.size && MediaWire.sha(bundled)==a.hash){
            part.writeBytes(bundled)
            if(!part.renameTo(final))throw IOException("Cannot commit bundled audio")
            return Cached(a,final)
        }
        val offset=part.length().toInt()
        val data=MediaWire.block(request(host,key,"asset ${a.id} $offset"),a.size,offset)
        RandomAccessFile(part,"rw").use{it.seek(offset.toLong());it.write(data)}
        if(part.length()!=a.size.toLong())return null
        if(MediaWire.sha(part.readBytes())!=a.hash){part.delete();throw IOException("Video audio integrity check failed")}
        if(!part.renameTo(final))throw IOException("Cannot commit cached audio")
        return Cached(a,final)
    }
    fun start(sessionId:()->Long?,hostFor:(Long)->String?,keyFor:()->String){
        scope.launch {
            while(isActive){
                val id=sessionId();val key=keyFor();val host=id?.let(hostFor)
                if(id!=session||host.orEmpty()!=endpoint||key!=credentials){clear();session=id;endpoint=host.orEmpty();credentials=key}
                if(id==null||host==null||!VoiceBridgeSettings.valid(host,key)){
                    _message.value="Approve HARALD and configure Wi-Fi voice bridge";delay(400);continue
                }
                try{
                    val now=SystemClock.elapsedRealtime()
                    val s=withContext(Dispatchers.IO){readStatus(request(host,key,"status"),id,now,SystemClock.elapsedRealtime())}
                    if(sessionId()!=id||hostFor(id)!=host||keyFor()!=key){clear();continue}
                    _status.value=s
                    if(lastManifest==0L||now-lastManifest>60000){
                        val list=withContext(Dispatchers.IO){manifest(request(host,key,"manifest"))}
                        if(sessionId()!=id||hostFor(id)!=host||keyFor()!=key){clear();continue}
                        assets=list;cached.entries.removeAll{e->list.none{it==e.value.asset}};lastManifest=now
                        withContext(Dispatchers.IO){dir.listFiles()?.filter{f->list.none{f.name=="${it.hash}.m4a"||f.name=="${it.hash}.part"}}?.forEach{it.delete()}}
                    }
                    val next=assets.sortedBy{if(it.id==s.id)0 else 1}.firstOrNull{cached[it.id]?.asset!=it}
                    if(next==null&&!s.playing)report("${cached.size}/2 video audio tracks ready · waiting for playback")
                    if(next!=null&&now>=retryAfter&&!AudioPriority.navigation){
                        report("Caching video ${next.id} audio…")
                        val item=withContext(Dispatchers.IO){cacheStep(host,key,next)}
                        if(sessionId()!=id||hostFor(id)!=host||keyFor()!=key){clear();continue}
                        if(item!=null)cached[next.id]=item
                    }
                }catch(e:CancellationException){throw e}catch(e:Exception){
                    retryAfter=SystemClock.elapsedRealtime()+500
                    report("Media waiting: ${e.message?.take(110) ?: "connection busy"}")
                    if(_status.value?.fresh()!=true)_status.value=null
                }
                delay(250)
            }
        }
        scope.launch {
            while(isActive){
                try{tick(sessionId(),hostFor,keyFor)}catch(e:Exception){closePlayer();report("Video audio: ${e.message?.take(100)}")}
                delay(100)
            }
        }
    }
    @Suppress("MissingPermission")
    private fun tick(sid:Long?,hostFor:(Long)->String?,keyFor:()->String){
        val s=_status.value?.takeIf{it.session==sid&&it.fresh()&&hostFor(it.session)==endpoint&&keyFor()==credentials}
        val playing=s?.playing==true
        if(playing&&music.player.playWhenReady)music.player.pause() // never restart user music automatically
        AudioPriority.video=playing
        if(s==null||!playing){pause();if(s==null||s.id==0)closePlayer();return}
        // Keep the existing voice worker's ownership of SCO; no changes to its route.
        if(AudioPriority.voiceRoute||audio.mode!=AudioManager.MODE_NORMAL){pause();report("Waiting for call audio route to release");return}
        if(Build.VERSION.SDK_INT<28){report("Video speaker routing requires Android 9+");pause();return}
        val device=audio.getDevices(AudioManager.GET_DEVICES_OUTPUTS).firstOrNull{isBluetooth(it)}
        if(device==null){closePlayer();report("Connect Bluetooth speaker with media audio enabled");return}
        val a=cached[s.id] ?: run{closePlayer();report("Waiting for video ${s.id} audio cache");return}
        if(loaded!=a||player==null){
            closePlayer();val p=MediaPlayer();player=p;loaded=a
            try{
                p.setAudioAttributes(AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_MEDIA).setContentType(AudioAttributes.CONTENT_TYPE_MOVIE).build())
                p.setVolume(0f,0f);p.setDataSource(a.file.absolutePath)
                // Like HARALD music, let Android's selected media output handle A2DP/LE audio.
                // A device ID is not a stable identity across the SCO-to-A2DP transition.
                p.setOnPreparedListener{if(player===p){prepared=true;report("Video ${s.id} decoder ready")}}
                p.setOnSeekCompleteListener{if(player===p)seeking=false}
                p.setOnErrorListener{_,what,extra->if(player===p){closePlayer();retryAfter=SystemClock.elapsedRealtime()+2000;report("Audio decoder error $what/$extra")};true}
                p.prepareAsync()
            }catch(e:Exception){closePlayer();throw e}
            return
        }
        val p=player ?: return
        if(!prepared)return
        val now=SystemClock.elapsedRealtime();val duration=p.duration.toLong().coerceAtLeast(0)
        val target=MediaWire.target(s.position,s.age,now-s.received,duration)
        if(duration<=0||target>=duration){pause();return}
        val drift=kotlin.math.abs(p.currentPosition.toLong()-target)
        if(seeking){if(now-lastSeek>2500){closePlayer();report("Audio seek timed out")};return}
        if(epoch!=s.epoch||needsSync){
            p.setVolume(0f,0f);seeking=true;needsSync=false;lastSeek=now;epoch=s.epoch
            p.seekTo(target,MediaPlayer.SEEK_CLOSEST);return
        }
        // Start after the initial seek BEFORE considering drift corrections. V69 could
        // repeatedly seek while still stopped and never reach its unmute path.
        if(!p.isPlaying){p.start();routedSince=now;lastSeek=now}
        val actual=p.routedDevice
        if(actual!=null&&!isBluetooth(actual)){
            p.setVolume(0f,0f);report("Select Bluetooth speaker in Android media output (route=${actual.type})");return
        }
        if(actual==null && now-routedSince<800){p.setVolume(0f,0f);return}
        // Some vendor implementations return null for the routed device. Use the
        // OS-selected media route in that case, after a bounded settling period.
        val gain=s.volume/100f * if(AudioPriority.navigation)0.15f else 1f
        p.setVolume(gain,gain)
        report("Video ${s.id} playing · volume ${s.volume}% · route ${actual?.type ?: "system media"} · drift ${drift} ms")
        if(MediaWire.correctDrift(drift,now-lastSeek,now-routedSince)){
            seeking=true;lastSeek=now;p.seekTo(target,MediaPlayer.SEEK_CLOSEST)
        }
    }
    private fun isBluetooth(d:AudioDeviceInfo):Boolean = d.type==AudioDeviceInfo.TYPE_BLUETOOTH_A2DP || (Build.VERSION.SDK_INT>=31&&d.type==AudioDeviceInfo.TYPE_BLE_HEADSET) || (Build.VERSION.SDK_INT>=31&&d.type==AudioDeviceInfo.TYPE_BLE_SPEAKER)
}
