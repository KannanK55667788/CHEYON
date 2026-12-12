package com.visteon.connect.data.music

import android.content.ComponentName
import android.content.Context
import android.graphics.Bitmap
import android.media.AudioDeviceInfo
import android.media.AudioManager
import android.net.Uri
import androidx.core.content.ContextCompat
import androidx.media3.common.AudioAttributes
import androidx.media3.common.C
import androidx.media3.common.MediaItem
import androidx.media3.common.MediaMetadata
import androidx.media3.common.Player
import androidx.media3.exoplayer.ExoPlayer
import androidx.media3.session.MediaController
import androidx.media3.session.SessionToken
import com.google.common.util.concurrent.ListenableFuture
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Job
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.isActive
import kotlinx.coroutines.launch

enum class RepeatMode { OFF, ALL, ONE }

data class Playlist(val name: String, val trackIds: List<String>)

data class MusicUiState(
    val library: List<Track> = emptyList(),
    val libraryLoaded: Boolean = false,
    val queue: List<Track> = emptyList(),
    val currentIndex: Int = -1,
    val isPlaying: Boolean = false,
    val positionMs: Long = 0,
    val durationMs: Long? = null,
    val shuffle: Boolean = false,
    val repeat: RepeatMode = RepeatMode.OFF,
    val volume: Float = 1f,
    val favorites: Set<String> = emptySet(),
    val recent: List<Track> = emptyList(),
    val playlists: List<Playlist> = emptyList(),
    val artwork: Bitmap? = null,
    val outputDevice: String = "Phone speaker",
    val error: String? = null,
) {
    val current: Track? get() = queue.getOrNull(currentIndex)
}

/**
 * Owns the single app-wide ExoPlayer. [PlaybackService] wraps it in a MediaSession, which
 * provides the media notification, lock-screen, system and headset controls. ExoPlayer
 * handles audio focus and becoming-noisy (headphones unplugged) natively.
 */
class MusicController(private val context: Context, private val scope: CoroutineScope, private val library: MusicLibrary) {

    val player: ExoPlayer = ExoPlayer.Builder(context)
        .setAudioAttributes(
            AudioAttributes.Builder().setUsage(C.USAGE_MEDIA).setContentType(C.AUDIO_CONTENT_TYPE_MUSIC).build(),
            /* handleAudioFocus = */ true,
        )
        .setHandleAudioBecomingNoisy(true)
        .build()

    private val _state = MutableStateFlow(MusicUiState())
    val state: StateFlow<MusicUiState> = _state.asStateFlow()

    private var progressJob: Job? = null
    private var controllerFuture: ListenableFuture<MediaController>? = null
    private var controller: MediaController? = null
    private var pendingPlay: Pair<List<Track>, Int>? = null
    private var artworkJob: Job? = null

    init {
        player.addListener(object : Player.Listener {
            override fun onIsPlayingChanged(isPlaying: Boolean) {
                _state.update { it.copy(isPlaying = isPlaying) }
                if (isPlaying) startProgress() else progressJob?.cancel()
            }

            override fun onMediaItemTransition(mediaItem: MediaItem?, reason: Int) {
                syncIndex()
            }

            override fun onPlaybackStateChanged(playbackState: Int) {
                if (playbackState == Player.STATE_READY) {
                    val d = player.duration.takeIf { it != C.TIME_UNSET && it > 0 }
                    _state.update { it.copy(durationMs = d ?: it.current?.durationMs) }
                }
            }

            override fun onPlayerError(error: androidx.media3.common.PlaybackException) {
                player.pause()
                _state.update { it.copy(error = "Playback error: ${error.errorCodeName}. Check the file or network and retry.", isPlaying = false) }
            }
        })
        val audio = context.getSystemService(AudioManager::class.java)
        audio?.registerAudioDeviceCallback(object : android.media.AudioDeviceCallback() {
            override fun onAudioDevicesAdded(addedDevices: Array<out AudioDeviceInfo>) = refreshOutput()
            override fun onAudioDevicesRemoved(removedDevices: Array<out AudioDeviceInfo>) = refreshOutput()
        }, null)
        refreshOutput()
    }

    fun refreshOutput() {
        val audio = context.getSystemService(AudioManager::class.java) ?: return
        val outputs = audio.getDevices(AudioManager.GET_DEVICES_OUTPUTS)
        val preferred = outputs.firstOrNull {
            it.type in setOf(AudioDeviceInfo.TYPE_BLUETOOTH_A2DP, AudioDeviceInfo.TYPE_WIRED_HEADPHONES, AudioDeviceInfo.TYPE_WIRED_HEADSET, AudioDeviceInfo.TYPE_USB_HEADSET)
        }
        val label = when (preferred?.type) {
            AudioDeviceInfo.TYPE_BLUETOOTH_A2DP -> "Bluetooth: ${preferred.productName}"
            AudioDeviceInfo.TYPE_WIRED_HEADPHONES, AudioDeviceInfo.TYPE_WIRED_HEADSET -> "Wired headphones"
            AudioDeviceInfo.TYPE_USB_HEADSET -> "USB audio"
            else -> "Phone speaker"
        }
        _state.update { it.copy(outputDevice = label) }
    }

    suspend fun loadLibrary() {
        val tracks = runCatching { library.queryMediaStore() }.getOrElse {
            _state.update { s -> s.copy(error = "Could not read music library") }
            emptyList()
        }
        _state.update { it.copy(library = (tracks + it.library.filter { t -> t.source == TrackSource.DOCUMENT }).distinctBy { t -> t.id }, libraryLoaded = true) }
    }

    suspend fun addDocuments(uris: List<Uri>) {
        val added = uris.mapNotNull { library.fromDocument(it) }
        _state.update { it.copy(library = (it.library + added).distinctBy { t -> t.id }) }
    }

    fun playFrom(tracks: List<Track>, startIndex: Int) {
        if (tracks.isEmpty()) return
        pendingPlay = tracks.toList() to startIndex.coerceIn(0, tracks.lastIndex)
        _state.update { it.copy(error = null) }
        ensureSession()
    }

    private fun playPending() {
        val (tracks, index) = pendingPlay ?: return
        pendingPlay = null
        try {
            // Update the UI queue before synchronous player transition callbacks.
            _state.update { it.copy(queue = tracks, currentIndex = index, error = null) }
            player.setMediaItems(tracks.map(::toMediaItem), index, 0)
            player.prepare()
            player.play()
            syncIndex()
        } catch (e: Exception) {
            _state.update { it.copy(error = "Cannot start playback: ${e.message}", isPlaying = false) }
        }
    }

    fun enqueue(track: Track) {
        if (_state.value.queue.isEmpty()) return playFrom(listOf(track), 0)
        player.addMediaItem(toMediaItem(track))
        _state.update { it.copy(queue = it.queue + track) }
    }

    fun togglePlay() {
        if (player.mediaItemCount == 0) return
        if (player.playWhenReady) player.pause()
        else if (controller?.isConnected == true) { if (player.playbackState == Player.STATE_IDLE) player.prepare(); player.play() }
        else _state.value.current?.let { playFrom(_state.value.queue, _state.value.currentIndex) }
    }
    fun next() = player.seekToNextMediaItem()
    fun previous() = player.seekToPrevious()
    fun seekTo(ms: Long) {
        player.seekTo(ms)
        _state.update { it.copy(positionMs = ms) }
    }

    fun toggleShuffle() {
        player.shuffleModeEnabled = !player.shuffleModeEnabled
        _state.update { it.copy(shuffle = player.shuffleModeEnabled) }
    }

    fun cycleRepeat() {
        val next = when (_state.value.repeat) { RepeatMode.OFF -> RepeatMode.ALL; RepeatMode.ALL -> RepeatMode.ONE; RepeatMode.ONE -> RepeatMode.OFF }
        player.repeatMode = when (next) { RepeatMode.OFF -> Player.REPEAT_MODE_OFF; RepeatMode.ALL -> Player.REPEAT_MODE_ALL; RepeatMode.ONE -> Player.REPEAT_MODE_ONE }
        _state.update { it.copy(repeat = next) }
    }

    private var baseVolume=1f
    private var navigationDuck=false
    fun setNavigationDuck(enabled:Boolean){
        if(navigationDuck==enabled)return
        navigationDuck=enabled
        player.volume=baseVolume * if(enabled)0.15f else 1f
    }
    fun setVolume(v: Float) {
        baseVolume=v.coerceIn(0f,1f)
        player.volume=baseVolume * if(navigationDuck)0.15f else 1f
        _state.update { it.copy(volume = baseVolume) }
    }

    fun toggleFavorite(track: Track) = _state.update {
        it.copy(favorites = if (track.id in it.favorites) it.favorites - track.id else it.favorites + track.id)
    }

    fun createPlaylist(name: String, trackIds: List<String>) {
        val clean = name.trim().take(40)
        if (clean.isEmpty()) return
        _state.update { it.copy(playlists = it.playlists.filterNot { p -> p.name == clean } + Playlist(clean, trackIds)) }
    }

    fun clearError() = _state.update { it.copy(error = null) }

    private fun syncIndex() {
        val index = player.currentMediaItemIndex
        val track = _state.value.queue.getOrNull(index)
        _state.update {
            it.copy(
                currentIndex = index,
                durationMs = track?.durationMs,
                positionMs = player.currentPosition,
                recent = if (track != null) (listOf(track) + it.recent.filterNot { r -> r.id == track.id }).take(12) else it.recent,
                artwork = null,
            )
        }
        artworkJob?.cancel()
        if (track != null && track.source != TrackSource.ONLINE) artworkJob = scope.launch {
            val art = library.artwork(track.uri)
            if (_state.value.current?.id == track.id) _state.update { it.copy(artwork = art) }
        }
    }

    private fun startProgress() {
        progressJob?.cancel()
        progressJob = scope.launch {
            while (isActive) {
                _state.update { it.copy(positionMs = player.currentPosition.coerceAtLeast(0)) }
                delay(500)
            }
        }
    }

    /** Binding lets MediaSessionService manage foreground promotion when playback is ready.
     * Avoid startForegroundService before buffering completes (Android foreground timeout).
     */
    private fun ensureSession() {
        if (controller?.isConnected == true) { playPending(); return }
        if (controllerFuture != null) return
        try {
            val token = SessionToken(context, ComponentName(context, PlaybackService::class.java))
            val future = MediaController.Builder(context, token)
                .setListener(object : MediaController.Listener {
                    override fun onDisconnected(disconnected: MediaController) {
                        if (controller === disconnected) {
                            controller = null
                            controllerFuture?.let { MediaController.releaseFuture(it) }
                            controllerFuture = null
                            _state.update { it.copy(isPlaying = false, error = "Music session disconnected — tap play to retry") }
                        }
                    }
                }).buildAsync()
            controllerFuture = future
            future.addListener({
                if (controllerFuture === future) {
                    try { controller = future.get(); playPending() }
                    catch (e: Exception) {
                        controllerFuture = null; controller = null; pendingPlay = null
                        MediaController.releaseFuture(future)
                        _state.update { it.copy(error = "Music session unavailable: ${e.message}", isPlaying = false) }
                    }
                }
            }, ContextCompat.getMainExecutor(context))
        } catch (e: Exception) {
            controllerFuture = null; pendingPlay = null
            _state.update { it.copy(error = "Music session unavailable: ${e.message}") }
        }
    }

    private fun toMediaItem(track: Track): MediaItem = MediaItem.Builder()
        .setMediaId(track.id)
        .setUri(track.uri)
        .setMediaMetadata(
            MediaMetadata.Builder().setTitle(track.title).setArtist(track.artist).setAlbumTitle(track.album).build(),
        )
        .build()

    @Suppress("unused")
    private val serviceComponent = ComponentName(context, PlaybackService::class.java)
}
