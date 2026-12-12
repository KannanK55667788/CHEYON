package com.visteon.connect

import android.app.*
import android.content.Intent
import android.content.pm.ServiceInfo
import android.os.IBinder
import androidx.core.app.NotificationCompat
import androidx.core.app.ServiceCompat
import kotlinx.coroutines.*
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.asStateFlow

/** Explicitly armed foreground microphone session. Never silently starts at boot. */
class CheyonVoiceService: Service() {
    companion object {
        @Volatile var armed=false
            private set
        private val _status=MutableStateFlow("Hands-free not enabled")
        val status=_status.asStateFlow()
        private const val CHANNEL="cheyon_voice"
        private const val ID=57
    }
    private val scope=CoroutineScope(SupervisorJob()+Dispatchers.Main.immediate)
    @Volatile private var worker:VoiceAudioWorker?=null
    private var job:Job?=null
    private val container get()=(application as VisteonApp).container
    private var last=""
    private fun notification(text:String):Notification {
        val open=PendingIntent.getActivity(this,0,Intent(this,CheyonAudioActivity::class.java),PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE)
        val stop=PendingIntent.getService(this,1,Intent(this,CheyonVoiceService::class.java).setAction("STOP"),PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE)
        return NotificationCompat.Builder(this,CHANNEL).setSmallIcon(R.drawable.ic_stat_navigation).setContentTitle("CHEYON hands-free").setContentText(text).setOnlyAlertOnce(true).setOngoing(true).setContentIntent(open).addAction(0,"Stop listening",stop).build()
    }
    private fun report(text:String){
        scope.launch { if(armed&&last!=text){last=text;_status.value=text;getSystemService(NotificationManager::class.java).notify(ID,notification(text))} }
    }
    override fun onBind(intent:Intent?):IBinder?=null
    override fun onStartCommand(intent:Intent?,flags:Int,startId:Int):Int {
        if(intent?.action=="STOP"){_status.value="Hands-free stopped";stopSelf();return START_NOT_STICKY}
        if(job?.isActive==true)return START_NOT_STICKY
        try{
            getSystemService(NotificationManager::class.java).createNotificationChannel(NotificationChannel(CHANNEL,"CHEYON microphone session",NotificationManager.IMPORTANCE_LOW))
            ServiceCompat.startForeground(this,ID,notification("Waiting for approved vehicle BLE"),ServiceInfo.FOREGROUND_SERVICE_TYPE_MICROPHONE or ServiceInfo.FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE)
        }catch(e:Exception){_status.value="Cannot start hands-free: ${VoiceWire.describe(e)}";android.util.Log.e("CHEYON","Foreground start failed",e);stopSelf();return START_NOT_STICKY}
        armed=true
        _status.value="Hands-free enabled; checking vehicle connection"
        container.ble.autoReconnectEnabled=container.settings.value?.autoReconnect==true
        job=scope.launch {
            while(isActive&&armed){
                val prefs=VoiceBridgeSettings.prefs(this@CheyonVoiceService)
                val id=container.ble.session.value?.id
                val key=prefs.getString("token","")?:""
                fun host():String? = VoiceConnection.preferred(container.voiceEndpoint.value?.takeIf{it.sessionId==id}?.host,prefs.getString("host","").orEmpty(),key)
                if(!VoiceBridgeSettings.tokenValid(key)){report("Save voice token in HARALD Settings");delay(3000);continue}
                if(id==null){report("Waiting for approved VISTEON-QNX BLE connection");delay(1000);continue}
                val h=try { withContext(Dispatchers.IO){ VoiceConnection.resolve(this@CheyonVoiceService,container.voiceEndpoint.value?.takeIf{it.sessionId==id}?.host,prefs.getString("host", "").orEmpty(),key) } }
                catch(e:CancellationException){throw e}
                catch(e:Exception){report(VoiceWire.describe(e));delay(2000);continue}
                report("Connecting to CHEYON at $h")
                val permit={armed&&container.ble.session.value?.id==id&&host()==h}
                val w=VoiceAudioWorker(this@CheyonVoiceService,permit,::report);worker=w
                // Close an in-flight socket promptly on disconnect or endpoint change.
                val guard=launch{while(isActive&&permit())delay(250);w.stop()}
                try{withContext(Dispatchers.IO){w.run(h,key)}}
                catch(e:CancellationException){throw e}
                catch(e:Exception){report(VoiceWire.describe(e))}
                finally{guard.cancel();w.stop();worker=null}
                delay(2500)
            }
        }
        return START_NOT_STICKY
    }
    override fun onDestroy(){
        if(armed)_status.value="Hands-free stopped"
        armed=false;worker?.stop();scope.cancel()
        stopForeground(STOP_FOREGROUND_REMOVE);super.onDestroy()
    }
}
