package com.visteon.connect.data.navigation

import com.visteon.connect.core.ble.DiagnosticsStore
import com.visteon.connect.core.ble.GattResult
import com.visteon.connect.core.ble.GattSession
import com.visteon.connect.core.ble.LogLevel
import com.visteon.connect.core.ble.NavigationPacketSink
import com.visteon.connect.core.protocol.Maneuver
import com.visteon.connect.core.protocol.NavigationPacket
import com.visteon.connect.core.protocol.NavigationPacketEncoder
import com.visteon.connect.core.protocol.NavigationState
import com.visteon.connect.core.protocol.SequenceCounter
import com.visteon.connect.core.protocol.toHex
import com.visteon.connect.domain.model.NavigationSnapshot
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.channels.Channel
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.isActive
import kotlinx.coroutines.launch
import kotlinx.coroutines.withTimeoutOrNull

enum class SkipReason(val label: String) {
    DISABLED("Transmission disabled"),
    NOT_CONNECTED("Vehicle not ready"),
    NO_NAVIGATION("No active navigation"),
    PRE_RECONNECT("Waiting for fresh guidance after reconnect"),
    STALE("Guidance is stale; heartbeat paused"),
    UNSUPPORTED("Maneuver unsupported by vehicle displays"),
}

sealed interface TransmissionDecision {
    data class Send(val state: NavigationState, val maneuver: Maneuver, val distanceM: Long, val remainingM: Long, val remainingS: Long) :
        TransmissionDecision
    data class Skip(val reason: SkipReason) : TransmissionDecision
}

/** Pure decision logic, unit tested in isolation from timing and BLE. */
object TransmissionPolicy {
    fun decide(
        snapshot: NavigationSnapshot?,
        nowElapsedMs: Long,
        session: GattSession?,
        enabled: Boolean,
        staleAfterMs: Long,
    ): TransmissionDecision {
        if (!enabled) return TransmissionDecision.Skip(SkipReason.DISABLED)
        if (session == null) return TransmissionDecision.Skip(SkipReason.NOT_CONNECTED)
        if (snapshot == null) return TransmissionDecision.Skip(SkipReason.NO_NAVIGATION)
        if (snapshot.capturedAtElapsedMs < session.startedAtElapsedMs) return TransmissionDecision.Skip(SkipReason.PRE_RECONNECT)
        if (nowElapsedMs - snapshot.capturedAtElapsedMs > staleAfterMs) return TransmissionDecision.Skip(SkipReason.STALE)
        if (snapshot.state == NavigationState.ACTIVE && snapshot.transmittedManeuver == Maneuver.NONE) return TransmissionDecision.Skip(SkipReason.UNSUPPORTED)
        return TransmissionDecision.Send(
            state = snapshot.state,
            maneuver = snapshot.transmittedManeuver,
            distanceM = snapshot.distanceToNextTurnM,
            remainingM = snapshot.remainingDistanceM,
            remainingS = snapshot.remainingTimeS,
        )
    }

    fun clampUInt(value: Long): UInt = value.coerceIn(0L, UInt.MAX_VALUE.toLong()).toUInt()
}

data class TransmitterStatus(
    val enabled: Boolean = false,
    val lastSkip: SkipReason? = SkipReason.DISABLED,
    val lastPacketHex: String? = null,
    val lastSequence: UInt? = null,
    val lastResult: GattResult? = null,
    val sessionId: Long? = null,
    val consecutiveFailures: Int = 0,
)

/**
 * Sends the latest navigation snapshot roughly once per second while enabled, using a
 * fresh sequence number for every write. Changed instructions are sent promptly
 * (rate-limited by [minGapMs]). Outdated packets are never queued: only the latest
 * snapshot exists, and each write waits for the GATT acknowledgement before the next.
 */
class NavigationTransmitter(
    private val scope: CoroutineScope,
    private val sink: NavigationPacketSink,
    private val diagnostics: DiagnosticsStore,
    private val clock: () -> Long,
    private val intervalMs: Long = 1_000,
    private val minGapMs: Long = 250,
    private val staleAfterMs: Long = 2_500,
) {
    private val latest = MutableStateFlow<NavigationSnapshot?>(null)
    private val wake = Channel<Unit>(Channel.CONFLATED)
    val sequence = SequenceCounter()

    private val _status = MutableStateFlow(TransmitterStatus())
    val status: StateFlow<TransmitterStatus> = _status.asStateFlow()

    @Volatile private var enabled = false
    private var currentSessionId: Long? = null

    init {
        scope.launch {
            sink.session.collect { session ->
                if (session != null && session.id != currentSessionId) {
                    currentSessionId = session.id
                    sequence.resetForNewSession(session.lastAcceptedSequence ?: 0u)
                    diagnostics.log(LogLevel.INFO, TAG, "Session ${session.id}: sequence base ${sequence.lastIssued}")
                    _status.update { it.copy(sessionId = session.id, consecutiveFailures = 0) }
                    wake.trySend(Unit)
                } else if (session == null) {
                    currentSessionId = null
                    _status.update { it.copy(sessionId = null) }
                }
            }
        }
        scope.launch { runLoop() }
    }

    fun setEnabled(value: Boolean) {
        if (enabled == value) return
        enabled = value
        _status.update { it.copy(enabled = value) }
        diagnostics.log(LogLevel.INFO, TAG, if (value) "Transmission enabled" else "Transmission disabled")
        wake.trySend(Unit)
    }

    /** Replace the snapshot. Instruction changes wake the loop for a prompt send. */
    fun update(snapshot: NavigationSnapshot?) {
        val previous = latest.value
        latest.value = snapshot
        val changed = previous == null || snapshot == null || previous.state != snapshot.state ||
            previous.providerManeuver != snapshot.providerManeuver
        if (changed) wake.trySend(Unit)
    }

    /** Sends one STOPPED packet (if possible) and stops the heartbeat. */
    fun stopNavigation() {
        val wasActive = latest.value != null
        latest.value = null
        if (!wasActive || !enabled) return
        scope.launch {
            val session = sink.session.value ?: return@launch
            transmit(TransmissionDecision.Send(NavigationState.STOPPED, Maneuver.NONE, 0, 0, 0), session)
        }
    }

    /** Debug packet generator: sends one user-validated packet with a fresh sequence. */
    suspend fun sendManual(state: NavigationState, maneuver: Maneuver, distanceM: Long, remainingM: Long, remainingS: Long): GattResult {
        val session = sink.session.value ?: return GattResult.StartFailed("not connected")
        return transmit(TransmissionDecision.Send(state, maneuver, distanceM, remainingM, remainingS), session)
    }

    private suspend fun runLoop() {
        var lastSentAt: Long? = null
        while (scope.isActive) {
            val now = clock()
            val due = lastSentAt?.let { it + intervalMs - now } ?: 0L
            if (due > 0) {
                val woken = withTimeoutOrNull(due) { wake.receive() } != null
                if (woken) {
                    val sinceLast = clock() - (lastSentAt ?: 0L)
                    if (sinceLast < minGapMs) delay(minGapMs - sinceLast)
                }
            } else if (lastSentAt == null) {
                // Nothing sent yet: wait for a wake-up or a regular tick.
                withTimeoutOrNull(intervalMs) { wake.receive() }
            }

            val session = sink.session.value
            when (val decision = TransmissionPolicy.decide(latest.value, clock(), session, enabled, staleAfterMs)) {
                is TransmissionDecision.Skip -> {
                    _status.update { it.copy(lastSkip = decision.reason) }
                    lastSentAt = null
                }
                is TransmissionDecision.Send -> {
                    transmit(decision, session!!)
                    lastSentAt = clock()
                    val sent = latest.value
                    if (sent?.state == NavigationState.STOPPED) latest.value = null
                }
            }
        }
    }

    private suspend fun transmit(decision: TransmissionDecision.Send, session: GattSession): GattResult {
        val packet = NavigationPacket(
            state = decision.state,
            maneuver = decision.maneuver,
            sequence = sequence.next(),
            distanceToNextTurnM = TransmissionPolicy.clampUInt(decision.distanceM),
            remainingDistanceM = TransmissionPolicy.clampUInt(decision.remainingM),
            remainingTimeS = TransmissionPolicy.clampUInt(decision.remainingS),
        )
        val bytes = NavigationPacketEncoder.encode(packet)
        val hex = bytes.toHex()
        diagnostics.recordAttempt(packet.sequence, hex)
        val result = sink.writeNavigation(bytes)
        diagnostics.recordResult(result, hex, clock())
        if (result !is GattResult.Success) {
            // No retry of the same packet: the next tick uses a new sequence number.
            diagnostics.log(LogLevel.WARN, TAG, "seq=${packet.sequence} session=${session.id} -> $result")
        }
        _status.update {
            it.copy(
                lastSkip = null,
                lastPacketHex = hex,
                lastSequence = packet.sequence,
                lastResult = result,
                consecutiveFailures = if (result is GattResult.Success) 0 else it.consecutiveFailures + 1,
            )
        }
        return result
    }

    companion object {
        private const val TAG = "NAV-TX"
    }
}
