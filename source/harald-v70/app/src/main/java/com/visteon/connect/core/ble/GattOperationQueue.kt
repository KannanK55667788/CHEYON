package com.visteon.connect.core.ble

import kotlinx.coroutines.CompletableDeferred
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import kotlinx.coroutines.withTimeoutOrNull

sealed interface GattResult {
    /** The remote device acknowledged the operation (ATT Write Response / Read Response). */
    data class Success(val value: ByteArray? = null, val latencyMs: Long) : GattResult
    /** The remote device answered with a non-success ATT/GATT status. */
    data class Rejected(val status: Int, val latencyMs: Long) : GattResult
    /** No callback arrived before the deadline. */
    data object Timeout : GattResult
    /** The Android stack refused to start the operation (busy, disconnected, invalid). */
    data class StartFailed(val reason: String) : GattResult
}

/**
 * Serialises every GATT operation. Android's BluetoothGatt only allows one outstanding
 * operation; starting another before the callback silently fails or corrupts state.
 *
 * Each [execute] call holds the mutex until the matching callback calls [complete]
 * or the timeout elapses, so operations can never overlap.
 */
class GattOperationQueue(
    private val timeoutMs: Long = DEFAULT_TIMEOUT_MS,
    private val clock: () -> Long,
) {
    private val mutex = Mutex()

    @Volatile
    private var pending: PendingOperation? = null

    private class PendingOperation(val name: String, val startedAt: Long) {
        val deferred = CompletableDeferred<GattResult>()
    }

    val isBusy: Boolean get() = pending != null

    suspend fun execute(name: String, onTimeout: () -> Unit = {}, start: () -> Boolean): GattResult = mutex.withLock {
        val operation = PendingOperation(name, clock())
        pending = operation
        try {
            val started = runCatching(start).getOrElse { return@withLock GattResult.StartFailed(it.message ?: "exception") }
            if (!started) return@withLock GattResult.StartFailed("$name was not accepted by the Bluetooth stack")
            withTimeoutOrNull(timeoutMs) { operation.deferred.await() } ?: run { onTimeout(); GattResult.Timeout }
        } catch (e: CancellationException) {
            // A late callback after cancellation must not satisfy another operation.
            onTimeout()
            throw e
        } finally {
            pending = null
        }
    }

    /** Called from BluetoothGattCallback (binder thread). */
    fun complete(success: Boolean, status: Int, value: ByteArray? = null, expectedName: String? = null) {
        val operation = pending ?: return
        if (expectedName != null && operation.name != expectedName) return
        val latency = clock() - operation.startedAt
        operation.deferred.complete(
            if (success) GattResult.Success(value, latency) else GattResult.Rejected(status, latency),
        )
    }

    /** Fails the in-flight operation immediately, e.g. on disconnect. */
    fun cancelPending(reason: String) {
        pending?.deferred?.complete(GattResult.StartFailed(reason))
    }

    companion object {
        const val DEFAULT_TIMEOUT_MS = 2_500L
    }
}
