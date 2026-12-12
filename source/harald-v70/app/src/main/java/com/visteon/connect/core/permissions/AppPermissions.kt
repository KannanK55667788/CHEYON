package com.visteon.connect.core.permissions

import android.Manifest
import android.content.Context
import android.content.pm.PackageManager
import android.os.Build
import androidx.core.content.ContextCompat

/** Runtime permission sets per API level. Requested only when the related feature is used. */
object AppPermissions {

    val bluetooth: Array<String>
        get() = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
            arrayOf(Manifest.permission.BLUETOOTH_SCAN, Manifest.permission.BLUETOOTH_CONNECT)
        } else {
            // Android 8–11 require location permission for BLE scan results.
            arrayOf(Manifest.permission.ACCESS_FINE_LOCATION)
        }

    val location: Array<String> = arrayOf(Manifest.permission.ACCESS_FINE_LOCATION, Manifest.permission.ACCESS_COARSE_LOCATION)

    val audioLibrary: Array<String>
        get() = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            arrayOf(Manifest.permission.READ_MEDIA_AUDIO)
        } else {
            arrayOf(Manifest.permission.READ_EXTERNAL_STORAGE)
        }

    val notifications: Array<String>
        get() = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) arrayOf(Manifest.permission.POST_NOTIFICATIONS) else emptyArray()

    fun hasAll(context: Context, permissions: Array<String>): Boolean =
        permissions.all { ContextCompat.checkSelfPermission(context, it) == PackageManager.PERMISSION_GRANTED }

    fun hasBluetooth(context: Context) = hasAll(context, bluetooth)
    fun hasLocation(context: Context) = permissionsGrantedAny(context, location)
    fun hasAudioLibrary(context: Context) = hasAll(context, audioLibrary)
    fun hasNotifications(context: Context) = hasAll(context, notifications)

    private fun permissionsGrantedAny(context: Context, permissions: Array<String>) =
        permissions.any { ContextCompat.checkSelfPermission(context, it) == PackageManager.PERMISSION_GRANTED }
}
