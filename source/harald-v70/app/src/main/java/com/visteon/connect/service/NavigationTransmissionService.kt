package com.visteon.connect.service

import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.content.Context
import android.content.Intent
import android.content.pm.ServiceInfo
import android.os.Build
import androidx.core.app.NotificationCompat
import androidx.core.app.ServiceCompat
import androidx.core.content.ContextCompat
import androidx.lifecycle.LifecycleService
import androidx.lifecycle.lifecycleScope
import com.visteon.connect.MainActivity
import com.visteon.connect.R
import com.visteon.connect.VisteonApp
import com.visteon.connect.domain.model.formatDistance
import kotlinx.coroutines.flow.combine
import kotlinx.coroutines.launch

/**
 * User-visible foreground service that keeps the 1 Hz navigation heartbeat alive while
 * the phone is locked or the user is in another tab. Type: connectedDevice (BLE).
 */
class NavigationTransmissionService : LifecycleService() {

    override fun onCreate() {
        super.onCreate()
        createChannel()
    }

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        super.onStartCommand(intent, flags, startId)
        val container = (application as VisteonApp).container
        when (intent?.action) {
            ACTION_STOP_NAVIGATION -> {
                container.stopNavigation()
                stopSelf()
                return START_NOT_STICKY
            }
            ACTION_DISCONNECT -> {
                container.stopNavigation()
                container.ble.disconnect()
                stopSelf()
                return START_NOT_STICKY
            }
        }
        val type = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) ServiceInfo.FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE else 0
        ServiceCompat.startForeground(this, NOTIFICATION_ID, buildNotification("Starting…", "Vehicle --"), type)

        lifecycleScope.launch {
            combine(container.activeSnapshot, container.ble.connection, container.transmitter.status) { nav, link, tx ->
                Triple(nav, link, tx)
            }.collect { (nav, link, tx) ->
                if (nav == null) {
                    stopSelf()
                    return@collect
                }
                val title = "${nav.instruction} · ${formatDistance(nav.distanceToNextTurnM)}"
                val body = "Vehicle ${link.state.label}" + (tx.lastSequence?.let { " · seq $it" } ?: "")
                getSystemService(NotificationManager::class.java).notify(NOTIFICATION_ID, buildNotification(title, body))
            }
        }
        return START_NOT_STICKY
    }

    private fun buildNotification(title: String, body: String) = NotificationCompat.Builder(this, CHANNEL_ID)
        .setSmallIcon(R.drawable.ic_stat_navigation)
        .setContentTitle(title)
        .setContentText(body)
        .setOngoing(true)
        .setOnlyAlertOnce(true)
        .setCategory(NotificationCompat.CATEGORY_NAVIGATION)
        .setContentIntent(activityIntent())
        .addAction(0, "Stop navigation", serviceIntent(ACTION_STOP_NAVIGATION, 1))
        .addAction(0, "Disconnect", serviceIntent(ACTION_DISCONNECT, 2))
        .build()

    private fun activityIntent() = PendingIntent.getActivity(
        this, 0, Intent(this, MainActivity::class.java), PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT,
    )

    private fun serviceIntent(action: String, code: Int) = PendingIntent.getService(
        this, code, Intent(this, NavigationTransmissionService::class.java).setAction(action),
        PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT,
    )

    private fun createChannel() {
        val channel = NotificationChannel(CHANNEL_ID, "Navigation transmission", NotificationManager.IMPORTANCE_LOW).apply {
            description = "Shown while turn-by-turn data is being sent to the vehicle"
        }
        getSystemService(NotificationManager::class.java).createNotificationChannel(channel)
    }

    companion object {
        private const val CHANNEL_ID = "navigation_tx"
        private const val NOTIFICATION_ID = 48
        const val ACTION_STOP_NAVIGATION = "com.visteon.connect.STOP_NAVIGATION"
        const val ACTION_DISCONNECT = "com.visteon.connect.DISCONNECT"

        fun start(context: Context) {
            ContextCompat.startForegroundService(context, Intent(context, NavigationTransmissionService::class.java))
        }
    }
}
