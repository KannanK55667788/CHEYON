package com.visteon.connect.data.navigation

import com.visteon.connect.BuildConfig
import com.visteon.connect.core.protocol.NavigationState
import com.visteon.connect.core.protocol.ProviderManeuver
import com.visteon.connect.domain.model.NavigationSnapshot
import com.visteon.connect.domain.model.NavigationSource
import com.visteon.connect.domain.model.ProviderAvailability
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Job
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.isActive
import kotlinx.coroutines.launch

interface NavigationProvider {
    val source: NavigationSource
    val displayName: String
    val availability: StateFlow<ProviderAvailability>
    val snapshot: StateFlow<NavigationSnapshot?>
    fun stop()
}

data class RouteStep(val maneuver: ProviderManeuver, val lengthM: Long, val instruction: String, val road: String)

enum class SimulatorRunState { STOPPED, RUNNING, PAUSED }

data class SimulatorState(
    val runState: SimulatorRunState = SimulatorRunState.STOPPED,
    val useRouteScript: Boolean = true,
    val stepIndex: Int = 0,
    val manualManeuver: ProviderManeuver = ProviderManeuver.TURN_LEFT,
    val manualNavState: NavigationState = NavigationState.ACTIVE,
    val manualDistanceM: Long = 350,
    val manualRemainingM: Long = 4_200,
    val manualRemainingS: Long = 540,
    val autoProgress: Boolean = true,
    val speedMps: Double = 12.5,
)

/**
 * Functional navigation simulator. Produces real snapshots driven by a clock,
 * but they are never presented as GPS navigation and are only transmitted to the
 * vehicle when the user explicitly enables bench-test transmission.
 */
class SimulatedNavigationProvider(
    private val scope: CoroutineScope,
    private val clock: () -> Long,
    private val tickMs: Long = 1_000,
) : NavigationProvider {

    override val source = NavigationSource.SIMULATOR
    override val displayName = "Navigation simulator"
    override val availability: StateFlow<ProviderAvailability> = MutableStateFlow(ProviderAvailability.Available)

    private val _snapshot = MutableStateFlow<NavigationSnapshot?>(null)
    override val snapshot: StateFlow<NavigationSnapshot?> = _snapshot.asStateFlow()

    private val _state = MutableStateFlow(SimulatorState())
    val state: StateFlow<SimulatorState> = _state.asStateFlow()

    private var progressIntoStep = 0.0
    private var arrivedTicks = 0
    private var job: Job? = null

    fun configure(transform: (SimulatorState) -> SimulatorState) {
        _state.value = transform(_state.value)
        if (_state.value.runState != SimulatorRunState.STOPPED) emit()
    }

    fun start() {
        if (_state.value.runState == SimulatorRunState.STOPPED) {
            progressIntoStep = 0.0
            arrivedTicks = 0
            _state.value = _state.value.copy(stepIndex = 0)
        }
        _state.value = _state.value.copy(runState = SimulatorRunState.RUNNING)
        emit()
        job?.cancel()
        job = scope.launch {
            while (isActive && _state.value.runState == SimulatorRunState.RUNNING) {
                delay(tickMs)
                advance(tickMs / 1000.0)
                emit()
            }
        }
    }

    /** Paused guidance stops being refreshed, so the transmitter treats it as stale. */
    fun pause() {
        job?.cancel()
        _state.value = _state.value.copy(runState = SimulatorRunState.PAUSED)
    }

    override fun stop() {
        job?.cancel()
        _state.value = _state.value.copy(runState = SimulatorRunState.STOPPED, stepIndex = 0)
        _snapshot.value = null
    }

    private fun advance(seconds: Double) {
        val s = _state.value
        val travelled = s.speedMps * seconds
        if (!s.useRouteScript) {
            if (!s.autoProgress) return
            val nextDist = (s.manualDistanceM - travelled.toLong()).coerceAtLeast(0)
            _state.value = s.copy(
                manualDistanceM = if (nextDist == 0L) 400 else nextDist,
                manualRemainingM = (s.manualRemainingM - travelled.toLong()).coerceAtLeast(0),
                manualRemainingS = (s.manualRemainingS - seconds.toLong()).coerceAtLeast(0),
            )
            return
        }
        val step = ROUTE_SCRIPT[s.stepIndex]
        if (step.maneuver == ProviderManeuver.DESTINATION && remainingInStep(s) <= 0) {
            arrivedTicks += 1
            if (arrivedTicks > ARRIVED_HOLD_TICKS) stop()
            return
        }
        progressIntoStep += travelled
        if (progressIntoStep >= step.lengthM && s.stepIndex < ROUTE_SCRIPT.lastIndex) {
            progressIntoStep -= step.lengthM
            _state.value = s.copy(stepIndex = s.stepIndex + 1)
        } else if (progressIntoStep >= step.lengthM) {
            progressIntoStep = step.lengthM.toDouble()
        }
    }

    private fun remainingInStep(s: SimulatorState): Long =
        (ROUTE_SCRIPT[s.stepIndex].lengthM - progressIntoStep).toLong().coerceAtLeast(0)

    private fun emit() {
        val s = _state.value
        if (s.runState == SimulatorRunState.STOPPED) return
        val now = clock()
        _snapshot.value = if (s.useRouteScript) {
            val step = ROUTE_SCRIPT[s.stepIndex]
            val toTurn = remainingInStep(s)
            val remaining = toTurn + ROUTE_SCRIPT.drop(s.stepIndex + 1).sumOf { it.lengthM }
            val arrived = step.maneuver == ProviderManeuver.DESTINATION && toTurn <= 0
            NavigationSnapshot(
                state = if (arrived) NavigationState.ARRIVED else NavigationState.ACTIVE,
                providerManeuver = step.maneuver,
                distanceToNextTurnM = toTurn,
                remainingDistanceM = remaining,
                remainingTimeS = (remaining / s.speedMps).toLong(),
                instruction = if (arrived) "You have arrived" else step.instruction,
                currentRoad = ROUTE_SCRIPT.getOrNull(s.stepIndex - 1)?.road ?: "Start",
                nextRoad = step.road,
                capturedAtElapsedMs = now,
                source = source,
            )
        } else {
            NavigationSnapshot(
                state = s.manualNavState,
                providerManeuver = s.manualManeuver,
                distanceToNextTurnM = s.manualDistanceM,
                remainingDistanceM = s.manualRemainingM,
                remainingTimeS = s.manualRemainingS,
                instruction = s.manualManeuver.name.lowercase().replace('_', ' ').replaceFirstChar { it.uppercase() },
                capturedAtElapsedMs = now,
                source = source,
            )
        }
    }

    companion object {
        const val ARRIVED_HOLD_TICKS = 5
        val ROUTE_SCRIPT = listOf(
            RouteStep(ProviderManeuver.STRAIGHT, 420, "Continue straight", "Avenue des Ateliers"),
            RouteStep(ProviderManeuver.TURN_LEFT, 380, "Turn left", "Rue du Capteur"),
            RouteStep(ProviderManeuver.TURN_SLIGHT_RIGHT, 300, "Keep slightly right", "Boulevard Horizon"),
            RouteStep(ProviderManeuver.ROUNDABOUT_ENTER, 260, "Enter the roundabout", "Rond-point Central"),
            RouteStep(ProviderManeuver.TURN_RIGHT, 340, "Turn right", "Quai du Tableau"),
            RouteStep(ProviderManeuver.TURN_SLIGHT_LEFT, 220, "Keep slightly left", "Allée des Cadrans"),
            RouteStep(ProviderManeuver.DESTINATION, 180, "Destination ahead", "Visteon Test Bench"),
        )
    }
}

/**
 * Google Navigation SDK provider. The SDK is not bundled in this build because it
 * requires a restricted API key, SDK terms acceptance and Google Cloud billing.
 * The provider reports itself unavailable instead of fabricating guidance.
 * See docs/google-navigation-setup.md for the integration steps.
 */
class GoogleNavigationProvider : NavigationProvider {
    override val source = NavigationSource.GOOGLE_NAVIGATION
    override val displayName = "Google Navigation SDK"
    override val availability: StateFlow<ProviderAvailability> = MutableStateFlow(
        ProviderAvailability.Unavailable(
            reason = if (BuildConfig.HAS_MAPS_API_KEY) {
                "An API key is configured, but the Navigation SDK dependency is not included in this build."
            } else {
                "No MAPS_API_KEY is configured and the Navigation SDK is not included in this build."
            },
            steps = listOf(
                "Enable Navigation SDK for Android in a billed Google Cloud project",
                "Restrict the key to com.visteon.connect and your signing SHA-1",
                "Add MAPS_API_KEY to secrets.properties (git-ignored)",
                "Add the Navigation SDK dependency and rebuild",
            ),
        ),
    )
    override val snapshot: StateFlow<NavigationSnapshot?> = MutableStateFlow(null)
    override fun stop() = Unit
}
