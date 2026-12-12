package com.visteon.connect.ui.screens

import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.aspectRatio
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.navigationBarsPadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.outlined.Bluetooth
import androidx.compose.material.icons.outlined.MusicNote
import androidx.compose.material.icons.outlined.Navigation
import androidx.compose.material.icons.outlined.Speed
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import com.visteon.connect.R
import com.visteon.connect.data.settings.AppMode
import com.visteon.connect.ui.components.PillButton
import com.visteon.connect.ui.theme.Vc

private data class Point(val icon: ImageVector, val title: String, val body: String)

private val OnboardingPoints = listOf(
    Point(Icons.Outlined.Bluetooth, "Connect to your vehicle", "Pair with the VISTEON-QNX Bluetooth server when you are in range."),
    Point(Icons.Outlined.Navigation, "Live navigation", "Send turn-by-turn guidance to the instrument cluster."),
    Point(Icons.Outlined.Speed, "Vehicle information", "See speed, battery and status only when a real source provides it."),
    Point(Icons.Outlined.MusicNote, "Enjoy music", "Play audio from your device library."),
)

@Composable
fun OnboardingScreen(onComplete: (AppMode) -> Unit) {
    Column(
        Modifier
            .fillMaxSize()
            .background(Vc.Background)
            .statusBarsPadding()
            .navigationBarsPadding()
            .verticalScroll(rememberScrollState())
            .padding(horizontal = 24.dp, vertical = 16.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
    ) {
        Spacer(Modifier.height(12.dp))
        Text("HARALD", style = MaterialTheme.typography.labelSmall, color = Vc.Accent)
        Text(
            "Your intelligent\nvehicle companion",
            style = MaterialTheme.typography.headlineLarge,
            color = Vc.TextPrimary,
            textAlign = TextAlign.Center,
            modifier = Modifier.padding(top = 8.dp).semantics { heading() },
        )

        Box(Modifier.fillMaxWidth().padding(vertical = 8.dp)) {
            Image(
                painterResource(R.drawable.car_front),
                contentDescription = null,
                modifier = Modifier.fillMaxWidth().aspectRatio(1280f / 714f),
                contentScale = ContentScale.Fit,
            )
            Box(
                Modifier
                    .fillMaxWidth()
                    .aspectRatio(1280f / 714f)
                    .background(Brush.verticalGradient(0.75f to Color.Transparent, 1f to Vc.Background)),
            )
        }

        Column(Modifier.fillMaxWidth(), verticalArrangement = Arrangement.spacedBy(16.dp)) {
            OnboardingPoints.forEach { point ->
                Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(14.dp)) {
                    Box(
                        Modifier.size(44.dp).clip(CircleShape).background(Vc.Elevated),
                        contentAlignment = Alignment.Center,
                    ) {
                        Icon(point.icon, null, tint = Vc.Accent, modifier = Modifier.size(20.dp))
                    }
                    Column {
                        Text(point.title, style = MaterialTheme.typography.titleSmall, color = Vc.TextPrimary)
                        Text(point.body, style = MaterialTheme.typography.bodySmall, color = Vc.TextSecondary)
                    }
                }
            }
        }

        Text(
            "Permissions are requested only when a feature needs them: Bluetooth for vehicle connection, " +
                "location for navigation, and audio access for the music library.",
            style = MaterialTheme.typography.bodySmall,
            color = Vc.TextDisabled,
            modifier = Modifier.padding(top = 20.dp),
        )

        Spacer(Modifier.height(24.dp))
        PillButton("Connect to vehicle", onClick = { onComplete(AppMode.LIVE) }, modifier = Modifier.fillMaxWidth())
        Text(
            "Connects to the VISTEON-QNX server. Unavailable values are shown as --.",
            style = MaterialTheme.typography.bodySmall,
            color = Vc.TextSecondary,
            textAlign = TextAlign.Center,
            modifier = Modifier.padding(top = 8.dp),
        )
    }
}
