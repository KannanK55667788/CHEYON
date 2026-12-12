package com.visteon.connect.ui.screens

import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.outlined.Add
import androidx.compose.material.icons.outlined.MusicNote
import androidx.compose.material.icons.outlined.Pause
import androidx.compose.material.icons.outlined.PlayArrow
import androidx.compose.material.icons.outlined.Repeat
import androidx.compose.material.icons.outlined.RepeatOne
import androidx.compose.material.icons.outlined.Shuffle
import androidx.compose.material.icons.outlined.SkipNext
import androidx.compose.material.icons.outlined.SkipPrevious
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Slider
import androidx.compose.material3.SliderDefaults
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import com.visteon.connect.AppContainer
import com.visteon.connect.core.permissions.AppPermissions
import com.visteon.connect.data.music.RepeatMode
import com.visteon.connect.data.music.Track
import com.visteon.connect.ui.components.DarkRoundButton
import com.visteon.connect.ui.components.GlowButton
import com.visteon.connect.ui.components.PillButton
import com.visteon.connect.ui.components.SectionHeader
import com.visteon.connect.ui.components.SoftCard
import com.visteon.connect.ui.theme.Vc
import kotlinx.coroutines.launch

private fun formatTime(ms: Long): String {
    val total = (ms / 1000).coerceAtLeast(0)
    return "%d:%02d".format(total / 60, total % 60)
}

@Composable
fun MusicScreen(container: AppContainer) {
    val music = container.music
    val state by music.state.collectAsStateWithLifecycle()
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    var hasAudio by remember { mutableStateOf(AppPermissions.hasAudioLibrary(context)) }

    val permissionLauncher = rememberLauncherForActivityResult(ActivityResultContracts.RequestMultiplePermissions()) {
        hasAudio = AppPermissions.hasAudioLibrary(context)
        if (hasAudio) scope.launch { music.loadLibrary() }
    }
    val pickLauncher = rememberLauncherForActivityResult(ActivityResultContracts.OpenMultipleDocuments()) { uris ->
        if (uris.isNotEmpty()) scope.launch { music.addDocuments(uris) }
    }

    LaunchedEffect(Unit) {
        music.refreshOutput()
        if (hasAudio && !state.libraryLoaded) music.loadLibrary()
    }

    var voiceSelectionSession by remember { mutableStateOf<Long?>(null) }
    var onlineQuery by remember { mutableStateOf("") }
    var onlineResults by remember { mutableStateOf(emptyList<Track>()) }
    var onlineStatus by remember { mutableStateOf("") }
    var onlineBusy by remember { mutableStateOf(false) }
    val voiceQuery by container.voiceQuery.collectAsStateWithLifecycle()
    LaunchedEffect(voiceQuery){val q=voiceQuery?:return@LaunchedEffect;if(q.kind==34){
        if(!container.voiceParked()||container.ble.session.value?.id!=q.sessionId||android.os.SystemClock.elapsedRealtime()-q.received>60000){container.voiceQuery.value=null;return@LaunchedEffect}
        voiceSelectionSession=q.sessionId;onlineQuery=q.text;onlineBusy=true;onlineStatus="Searching voice request…"
        try{val local=music.state.value.library.filter{it.title.contains(q.text,true)||it.artist.orEmpty().contains(q.text,true)};onlineResults=if(local.isNotEmpty())local else com.visteon.connect.data.music.searchAudius(q.text);onlineStatus=if(onlineResults.isEmpty())"No matching tracks" else "Select a matching track while parked"}catch(e:kotlinx.coroutines.CancellationException){throw e}catch(e:Exception){onlineStatus="Voice music search unavailable"}finally{onlineBusy=false}
        if(container.voiceQuery.value==q)container.voiceQuery.value=null
    }}
    val current = state.current
    val duration = state.durationMs ?: current?.durationMs

    Column(
        Modifier
            .fillMaxSize()
            .statusBarsPadding()
            .verticalScroll(rememberScrollState())
            .padding(horizontal = 20.dp, vertical = 16.dp),
        verticalArrangement = Arrangement.spacedBy(20.dp),
    ) {
        Column {
            Text("HARALD", style = MaterialTheme.typography.labelSmall, color = Vc.TextSecondary)
            Text(
                "Music",
                style = MaterialTheme.typography.headlineMedium,
                color = Vc.TextPrimary,
                modifier = Modifier.semantics { heading() },
            )
        }

        SoftCard(Modifier.fillMaxWidth()) {
            Text("Online music · Audius", style = MaterialTheme.typography.titleMedium)
            androidx.compose.material3.OutlinedTextField(onlineQuery, { onlineQuery = it }, label = { Text("Song or artist") }, singleLine = true, modifier = Modifier.fillMaxWidth())
            androidx.compose.material3.Button(enabled = !onlineBusy && onlineQuery.isNotBlank(), onClick = { scope.launch {
                voiceSelectionSession=null;onlineBusy = true; onlineStatus = "Searching…"
                try { onlineResults = com.visteon.connect.data.music.searchAudius(onlineQuery); onlineStatus = if (onlineResults.isEmpty()) "No free streamable matches" else "Select a track" }
                catch (e: Exception) { onlineStatus = "Online search unavailable: ${e.message}" }
                finally { onlineBusy = false }
            } }) { Text("Search online") }
            if (onlineStatus.isNotBlank()) Text(onlineStatus)
            onlineResults.forEachIndexed { index, track -> androidx.compose.material3.TextButton(enabled=voiceSelectionSession==null||container.voiceParked()&&container.ble.session.value?.id==voiceSelectionSession,onClick = { if(voiceSelectionSession==null||container.voiceParked()&&container.ble.session.value?.id==voiceSelectionSession)music.playFrom(onlineResults, index) }) { Text("${track.title} · ${track.artist.orEmpty()}") } }
            Text("Audio plays through the phone's selected audio output; BLE GATT does not carry audio.", style = MaterialTheme.typography.bodySmall)
        }
        // Now playing
        SoftCard(Modifier.fillMaxWidth(), padding = 22.dp) {
            Column(Modifier.fillMaxWidth(), horizontalAlignment = Alignment.CenterHorizontally) {
                Box(
                    Modifier.size(200.dp).clip(RoundedCornerShape(28.dp)).background(Vc.Elevated),
                    contentAlignment = Alignment.Center,
                ) {
                    val art = state.artwork
                    if (art != null) {
                        Image(art.asImageBitmap(), contentDescription = "Album art", modifier = Modifier.fillMaxSize(), contentScale = ContentScale.Crop)
                    } else {
                        Icon(Icons.Outlined.MusicNote, contentDescription = null, tint = Vc.TextDisabled, modifier = Modifier.size(64.dp))
                    }
                }
                Spacer(Modifier.height(18.dp))
                Text(
                    current?.title ?: "Nothing playing",
                    style = MaterialTheme.typography.titleLarge,
                    color = Vc.TextPrimary,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                    textAlign = TextAlign.Center,
                )
                Text(
                    current?.artist ?: if (current == null) "Pick a song from your library" else "Unknown artist",
                    style = MaterialTheme.typography.bodySmall,
                    color = Vc.TextSecondary,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                )

                Spacer(Modifier.height(12.dp))
                val canSeek = current != null && duration != null && duration > 0
                Slider(
                    value = if (canSeek) (state.positionMs.toFloat() / duration!!.toFloat()).coerceIn(0f, 1f) else 0f,
                    onValueChange = { v -> if (canSeek) music.seekTo((v * duration!!).toLong()) },
                    enabled = canSeek,
                    colors = SliderDefaults.colors(
                        thumbColor = Vc.Accent,
                        activeTrackColor = Vc.Accent,
                        inactiveTrackColor = Vc.Elevated,
                        disabledThumbColor = Vc.TickOff,
                        disabledActiveTrackColor = Vc.TickOff,
                        disabledInactiveTrackColor = Vc.Elevated,
                    ),
                )
                Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween) {
                    Text(formatTime(state.positionMs), style = MaterialTheme.typography.labelMedium, color = Vc.TextSecondary)
                    Text(if (duration != null) formatTime(duration) else "--:--", style = MaterialTheme.typography.labelMedium, color = Vc.TextSecondary)
                }

                Spacer(Modifier.height(16.dp))
                Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween, verticalAlignment = Alignment.CenterVertically) {
                    DarkRoundButton(Icons.Outlined.Shuffle, "Shuffle", onClick = { music.toggleShuffle() }, selected = state.shuffle)
                    DarkRoundButton(Icons.Outlined.SkipPrevious, "Previous track", onClick = { music.previous() }, size = 52.dp, enabled = current != null)
                    GlowButton(
                        icon = if (state.isPlaying) Icons.Outlined.Pause else Icons.Outlined.PlayArrow,
                        contentDescription = if (state.isPlaying) "Pause" else "Play",
                        size = 72.dp,
                        enabled = current != null,
                        onClick = { music.togglePlay() },
                    )
                    DarkRoundButton(Icons.Outlined.SkipNext, "Next track", onClick = { music.next() }, size = 52.dp, enabled = current != null)
                    DarkRoundButton(
                        if (state.repeat == RepeatMode.ONE) Icons.Outlined.RepeatOne else Icons.Outlined.Repeat,
                        "Repeat",
                        onClick = { music.cycleRepeat() },
                        selected = state.repeat != RepeatMode.OFF,
                    )
                }

                Spacer(Modifier.height(14.dp))
                Text("Output: ${state.outputDevice}", style = MaterialTheme.typography.labelMedium, color = Vc.TextSecondary)
            }
        }

        state.error?.let { message ->
            Text(
                message,
                style = MaterialTheme.typography.bodySmall,
                color = Vc.Critical,
                modifier = Modifier.clickable { music.clearError() },
            )
        }

        // Library
        SectionHeader("Library", trailing = "${state.library.size} songs")
        Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(12.dp)) {
            if (!hasAudio) {
                PillButton(
                    "Allow music access",
                    onClick = { permissionLauncher.launch(AppPermissions.audioLibrary) },
                    modifier = Modifier.weight(1f),
                )
            }
            PillButton(
                "Add files",
                onClick = { pickLauncher.launch(arrayOf("audio/*")) },
                primary = false,
                icon = Icons.Outlined.Add,
                modifier = Modifier.weight(1f),
            )
        }

        if (state.library.isEmpty()) {
            Text(
                if (hasAudio) "No songs found yet. Use Add files to pick songs from your phone."
                else "Allow music access to list the songs on your phone, or add files one by one.",
                style = MaterialTheme.typography.bodySmall,
                color = Vc.TextSecondary,
            )
        } else {
            SoftCard(Modifier.fillMaxWidth(), padding = 8.dp) {
                state.library.take(200).forEachIndexed { index, track ->
                    TrackRow(
                        track = track,
                        active = track.id == current?.id,
                        onClick = { music.playFrom(state.library, index) },
                    )
                }
            }
        }
        Spacer(Modifier.height(8.dp))
    }
}

@Composable
private fun TrackRow(track: Track, active: Boolean, onClick: () -> Unit) {
    Row(
        Modifier
            .fillMaxWidth()
            .clip(RoundedCornerShape(16.dp))
            .clickable(onClick = onClick)
            .padding(horizontal = 12.dp, vertical = 10.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(12.dp),
    ) {
        Icon(Icons.Outlined.MusicNote, null, tint = if (active) Vc.Accent else Vc.TextDisabled, modifier = Modifier.size(20.dp))
        Column(Modifier.weight(1f)) {
            Text(
                track.title,
                style = MaterialTheme.typography.titleSmall,
                color = if (active) Vc.Accent else Vc.TextPrimary,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
            )
            Text(
                track.artist ?: "Unknown artist",
                style = MaterialTheme.typography.bodySmall,
                color = Vc.TextSecondary,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
            )
        }
        Text(track.durationMs?.let { formatTime(it) } ?: "--:--", style = MaterialTheme.typography.labelMedium, color = Vc.TextSecondary)
    }
}
