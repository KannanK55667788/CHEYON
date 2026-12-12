package com.visteon.connect.core.ble

import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update

enum class LogLevel { INFO, WARN, ERROR }

data class LogEntry(val wallClockMs: Long, val level: LogLevel, val tag: String, val message: String)

data class TransmissionCounters(
    val attempted: Long = 0,
    val acknowledged: Long = 0,
    val rejected: Long = 0,
    val timeouts: Long = 0,
    val startFailures: Long = 0,
    val reconnections: Long = 0,
    val averageAckLatencyMs: Double? = null,
    val maxAckLatencyMs: Long? = null,
    val lastSequence: UInt? = null,
    val lastPayloadHex: String? = null,
    val lastAcknowledgedHex: String? = null,
    val lastWriteStatus: WriteStatus = WriteStatus.IDLE,
    val measuredRateHz: Double? = null,
)

/**
 * Bounded diagnostic counters and log. Latency is ATT acknowledgement latency measured
 * with the monotonic elapsed clock; it is not phone-to-dashboard end-to-end latency.
 * Location data and credentials are never written here.
 */
class DiagnosticsStore(private val capacity: Int = 400, private val wallClock: () -> Long = System::currentTimeMillis) {

    private val _counters = MutableStateFlow(TransmissionCounters())
    val counters: StateFlow<TransmissionCounters> = _counters.asStateFlow()

    private val _log = MutableStateFlow<List<LogEntry>>(emptyList())
    val log: StateFlow<List<LogEntry>> = _log.asStateFlow()

    private var latencySum = 0L
    private val ackTimes = ArrayDeque<Long>()

    fun log(level: LogLevel, tag: String, message: String) {
        _log.update { (it + LogEntry(wallClock(), level, tag, message)).takeLast(capacity) }
    }

    fun recordAttempt(sequence: UInt, hex: String) {
        _counters.update {
            it.copy(attempted = it.attempted + 1, lastSequence = sequence, lastPayloadHex = hex, lastWriteStatus = WriteStatus.SENDING)
        }
    }

    @Synchronized
    fun recordResult(result: GattResult, hex: String, elapsedNowMs: Long) {
        _counters.update { c ->
            when (result) {
                is GattResult.Success -> {
                    latencySum += result.latencyMs
                    val acked = c.acknowledged + 1
                    ackTimes.addLast(elapsedNowMs)
                    while (ackTimes.size > 10) ackTimes.removeFirst()
                    val rate = if (ackTimes.size >= 2) {
                        val span = (ackTimes.last() - ackTimes.first()).coerceAtLeast(1)
                        (ackTimes.size - 1) * 1000.0 / span
                    } else null
                    c.copy(
                        acknowledged = acked,
                        averageAckLatencyMs = latencySum.toDouble() / acked,
                        maxAckLatencyMs = maxOf(c.maxAckLatencyMs ?: 0L, result.latencyMs),
                        lastAcknowledgedHex = hex,
                        lastWriteStatus = WriteStatus.ACKNOWLEDGED,
                        measuredRateHz = rate,
                    )
                }
                is GattResult.Rejected -> c.copy(rejected = c.rejected + 1, lastWriteStatus = WriteStatus.REJECTED)
                GattResult.Timeout -> c.copy(timeouts = c.timeouts + 1, lastWriteStatus = WriteStatus.TIMEOUT)
                is GattResult.StartFailed -> c.copy(startFailures = c.startFailures + 1, lastWriteStatus = WriteStatus.REJECTED)
            }
        }
    }

    fun recordReconnection() = _counters.update { it.copy(reconnections = it.reconnections + 1) }

    @Synchronized
    fun reset() {
        latencySum = 0
        ackTimes.clear()
        _counters.value = TransmissionCounters()
    }

    fun exportText(): String = buildString {
        val c = counters.value
        appendLine("HARALD diagnostic export")
        appendLine("attempted=${c.attempted} acknowledged=${c.acknowledged} rejected=${c.rejected} timeouts=${c.timeouts} startFailures=${c.startFailures} reconnections=${c.reconnections}")
        appendLine("avgAckLatencyMs=${c.averageAckLatencyMs?.let { "%.1f".format(it) } ?: "--"} maxAckLatencyMs=${c.maxAckLatencyMs ?: "--"}")
        appendLine("lastSequence=${c.lastSequence ?: "--"} lastPayload=${c.lastPayloadHex ?: "--"}")
        appendLine("--- log ---")
        log.value.forEach { appendLine("${it.wallClockMs} ${it.level} [${it.tag}] ${it.message}") }
    }
}
