package com.visteon.connect.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.safeDrawingPadding
import androidx.compose.foundation.layout.WindowInsets
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.navigationBarsPadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.outlined.DirectionsCar
import androidx.compose.material.icons.outlined.Home
import androidx.compose.material.icons.outlined.MusicNote
import androidx.compose.material.icons.outlined.Navigation
import androidx.compose.material.icons.outlined.Settings
import com.visteon.connect.ui.screens.SettingsScreen
import androidx.compose.material3.Icon
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.ui.platform.LocalContext
import androidx.compose.material3.Scaffold
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.shadow
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.unit.dp
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import com.visteon.connect.AppContainer
import com.visteon.connect.data.settings.AppSettings
import com.visteon.connect.ui.screens.HomeScreen
import com.visteon.connect.ui.screens.MusicScreen
import com.visteon.connect.ui.screens.NavigateScreen
import com.visteon.connect.ui.screens.OnboardingScreen
import com.visteon.connect.ui.screens.VehicleScreen
import com.visteon.connect.ui.theme.Vc
import kotlinx.coroutines.launch

enum class MainTab(val label: String, val icon: ImageVector) {
    HOME("Home", Icons.Outlined.Home),
    NAVIGATE("Navigate", Icons.Outlined.Navigation),
    MUSIC("Music", Icons.Outlined.MusicNote),
    VEHICLE("Vehicle", Icons.Outlined.DirectionsCar),
    SETTINGS("Settings", Icons.Outlined.Settings),
}

@Composable
fun RootScreen(container: AppContainer) {
    val settings by container.settings.collectAsStateWithLifecycle()
    val current = settings
    val scope = rememberCoroutineScope()

    when {
        current == null -> Box(Modifier.fillMaxSize().background(Vc.Background))
        !current.onboardingComplete -> OnboardingScreen(
            onComplete = { mode -> scope.launch { container.settingsRepository.completeOnboarding(mode) } },
        )
        else -> MainScaffold(container = container, settings = current)
    }
}

@Composable
private fun MainScaffold(container: AppContainer, settings: AppSettings) {
    var selected by rememberSaveable { mutableStateOf(MainTab.HOME) }
    val voiceQuery by container.voiceQuery.collectAsStateWithLifecycle()
    val ctx=LocalContext.current
    LaunchedEffect(voiceQuery){when(voiceQuery?.kind){33->selected=MainTab.NAVIGATE;34->selected=MainTab.MUSIC;else->Unit}}
    voiceQuery?.takeIf{it.kind==35}?.let{q->AlertDialog(onDismissRequest={container.voiceQuery.value=null},title={Text("Phone dialer request")},text={Text(q.text)},confirmButton={TextButton(onClick={container.voiceQuery.value=null;if(container.voiceParked()&&container.ble.session.value?.id==q.sessionId&&android.os.SystemClock.elapsedRealtime()-q.received<60000&&q.text.matches(Regex("[+0-9]{3,18}"))){runCatching{ctx.startActivity(android.content.Intent(android.content.Intent.ACTION_DIAL,android.net.Uri.fromParts("tel",q.text,null)))}}}){Text("Open dialer")}},dismissButton={TextButton(onClick={container.voiceQuery.value=null}){Text("Cancel")}})}

    Scaffold(
        modifier = Modifier.background(Vc.Background).safeDrawingPadding(),
        containerColor = Vc.Background,
        contentWindowInsets = WindowInsets(0, 0, 0, 0),
        bottomBar = { HaraldBottomBar(selected = selected, onSelect = { selected = it }) },
    ) { padding ->
        Box(Modifier.fillMaxSize().padding(padding)) {
            when (selected) {
                MainTab.HOME -> HomeScreen(container = container, settings = settings, onNavigate = { selected = it })
                MainTab.NAVIGATE -> NavigateScreen(container = container, settings = settings)
                MainTab.MUSIC -> MusicScreen(container = container)
                MainTab.VEHICLE -> VehicleScreen(container = container, settings = settings)
                MainTab.SETTINGS -> SettingsScreen(container = container, settings = settings)
            }
        }
    }
}

/** Floating dark pill bar. The selected tab is a glowing yellow disc, like the reference buttons. */
@Composable
private fun HaraldBottomBar(selected: MainTab, onSelect: (MainTab) -> Unit) {
    val shape = RoundedCornerShape(32.dp)
    Box(Modifier.fillMaxWidth().background(Vc.Background).navigationBarsPadding().padding(horizontal = 16.dp, vertical = 10.dp)) {
        Row(
            Modifier
                .fillMaxWidth()
                .clip(shape)
                .background(Brush.verticalGradient(listOf(Vc.CardTop, Vc.CardBottom)))
                .border(1.dp, Color.White.copy(alpha = 0.07f), shape)
                .padding(horizontal = 10.dp, vertical = 8.dp),
            horizontalArrangement = Arrangement.SpaceBetween,
            verticalAlignment = Alignment.CenterVertically,
        ) {
            MainTab.entries.forEach { tab ->
                val active = tab == selected
                Box(
                    Modifier
                        .size(44.dp)
                        .then(if (active) Modifier.shadow(16.dp, CircleShape, ambientColor = Vc.Accent, spotColor = Vc.Accent) else Modifier)
                        .clip(CircleShape)
                        .then(
                            if (active) Modifier.background(Brush.linearGradient(listOf(Vc.AccentHighlight, Vc.Accent)))
                            else Modifier,
                        )
                        .clickable(role = Role.Tab) { onSelect(tab) }
                        .semantics { contentDescription = tab.label },
                    contentAlignment = Alignment.Center,
                ) {
                    Icon(tab.icon, contentDescription = null, tint = if (active) Vc.OnAccent else Vc.TextSecondary, modifier = Modifier.size(22.dp))
                }
            }
        }
    }
}
