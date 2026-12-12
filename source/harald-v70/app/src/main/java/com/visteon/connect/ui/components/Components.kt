package com.visteon.connect.ui.components

import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.animation.core.animateFloatAsState
import androidx.compose.animation.core.tween
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.rotate
import androidx.compose.ui.draw.shadow
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import com.visteon.connect.AppContainer
import com.visteon.connect.core.ble.BleLinkState
import com.visteon.connect.core.permissions.AppPermissions
import com.visteon.connect.core.protocol.ProviderManeuver
import com.visteon.connect.ui.theme.Vc
import com.visteon.connect.ui.theme.motionMs
import kotlin.math.cos
import kotlin.math.sin

const val UNAVAILABLE = "--"

fun Double?.orDash(pattern: String): String = this?.let { pattern.format(it) } ?: UNAVAILABLE

private val CardGradient = Brush.verticalGradient(listOf(Vc.CardTop, Vc.CardBottom))
private val CardEdge = Brush.verticalGradient(listOf(Color.White.copy(alpha = 0.08f), Color.White.copy(alpha = 0.01f)))

/** Soft matte-black card with a faint top highlight, like the reference design. */
@Composable
fun SoftCard(
    modifier: Modifier = Modifier,
    onClick: (() -> Unit)? = null,
    radius: Dp = 26.dp,
    padding: Dp = 18.dp,
    content: @Composable ColumnScope.() -> Unit,
) {
    val shape = RoundedCornerShape(radius)
    Column(
        modifier = modifier
            .clip(shape)
            .background(CardGradient)
            .border(1.dp, CardEdge, shape)
            .then(if (onClick != null) Modifier.clickable(role = Role.Button, onClick = onClick) else Modifier)
            .padding(padding),
        content = content,
    )
}

@Composable
fun SectionHeader(text: String, modifier: Modifier = Modifier, trailing: String? = null, onTrailingClick: (() -> Unit)? = null) {
    Row(modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.SpaceBetween) {
        Text(text, style = MaterialTheme.typography.titleLarge, color = Vc.TextPrimary)
        if (trailing != null) {
            Text(
                trailing,
                style = MaterialTheme.typography.labelMedium,
                color = Vc.TextSecondary,
                modifier = Modifier
                    .then(if (onTrailingClick != null) Modifier.clickable(role = Role.Button, onClick = onTrailingClick) else Modifier)
                    .padding(4.dp),
            )
        }
    }
}

@Composable
fun DemoBadge(modifier: Modifier = Modifier) {
    Text(
        "DEMO",
        modifier = modifier
            .clip(RoundedCornerShape(6.dp))
            .background(Vc.Accent.copy(alpha = 0.14f))
            .padding(horizontal = 8.dp, vertical = 3.dp),
        style = MaterialTheme.typography.labelSmall,
        color = Vc.Accent,
    )
}

fun BleLinkState.statusColor(): Color = when (this) {
    BleLinkState.READY -> Vc.Success
    BleLinkState.CONNECTING, BleLinkState.DISCOVERING, BleLinkState.SCANNING, BleLinkState.RECONNECTING -> Vc.Warning
    BleLinkState.PERMISSION_REQUIRED -> Vc.Critical
    else -> Vc.TextDisabled
}

@Composable
fun StatusDot(color: Color, modifier: Modifier = Modifier, size: Dp = 8.dp) {
    Box(modifier.size(size).clip(CircleShape).background(color))
}

@Composable
fun ConnectionPill(state: BleLinkState, isDemo: Boolean, modifier: Modifier = Modifier, onClick: (() -> Unit)? = null) {
    val (color, label) = if (isDemo) Vc.Accent to "Demo mode" else state.statusColor() to state.label
    Row(
        modifier
            .clip(CircleShape)
            .background(CardGradient)
            .border(1.dp, CardEdge, CircleShape)
            .then(if (onClick != null) Modifier.clickable(role = Role.Button, onClick = onClick) else Modifier)
            .padding(horizontal = 12.dp, vertical = 7.dp)
            .semantics { contentDescription = "Connection: $label" },
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(8.dp),
    ) {
        StatusDot(color)
        Text(label, style = MaterialTheme.typography.labelMedium, color = Vc.TextPrimary)
    }
}

/** The big glowing yellow circular button from the reference. */
@Composable
fun GlowButton(
    icon: ImageVector,
    contentDescription: String,
    onClick: () -> Unit,
    modifier: Modifier = Modifier,
    size: Dp = 72.dp,
    enabled: Boolean = true,
) {
    val fill = if (enabled) Brush.linearGradient(listOf(Vc.AccentHighlight, Vc.Accent)) else Brush.linearGradient(listOf(Vc.Elevated, Vc.Elevated))
    Box(
        modifier
            .size(size)
            .then(if (enabled) Modifier.shadow(24.dp, CircleShape, ambientColor = Vc.Accent, spotColor = Vc.Accent) else Modifier)
            .clip(CircleShape)
            .background(fill)
            .clickable(enabled = enabled, role = Role.Button, onClick = onClick)
            .semantics { this.contentDescription = contentDescription },
        contentAlignment = Alignment.Center,
    ) {
        Icon(icon, contentDescription = null, tint = if (enabled) Vc.OnAccent else Vc.TextDisabled, modifier = Modifier.size(size * 0.42f))
    }
}

/** Dark matte round button (top-bar buttons, secondary controls). */
@Composable
fun DarkRoundButton(
    icon: ImageVector,
    contentDescription: String,
    onClick: () -> Unit,
    modifier: Modifier = Modifier,
    size: Dp = 44.dp,
    selected: Boolean = false,
    enabled: Boolean = true,
) {
    Box(
        modifier
            .size(size)
            .clip(CircleShape)
            .background(CardGradient)
            .border(1.dp, if (selected) Vc.Accent.copy(alpha = 0.6f) else Color.White.copy(alpha = 0.07f), CircleShape)
            .clickable(enabled = enabled, role = Role.Button, onClick = onClick)
            .semantics { this.contentDescription = contentDescription },
        contentAlignment = Alignment.Center,
    ) {
        Icon(
            icon,
            contentDescription = null,
            tint = if (!enabled) Vc.TextDisabled else if (selected) Vc.Accent else Vc.TextPrimary,
            modifier = Modifier.size(size * 0.45f),
        )
    }
}

@Composable
fun PillButton(text: String, onClick: () -> Unit, modifier: Modifier = Modifier, primary: Boolean = true, enabled: Boolean = true, icon: ImageVector? = null) {
    val fill = when {
        !enabled -> Brush.linearGradient(listOf(Vc.Elevated, Vc.Elevated))
        primary -> Brush.linearGradient(listOf(Vc.AccentHighlight, Vc.Accent))
        else -> CardGradient
    }
    Row(
        modifier
            .clip(CircleShape)
            .background(fill)
            .then(if (!primary) Modifier.border(1.dp, Color.White.copy(alpha = 0.08f), CircleShape) else Modifier)
            .clickable(enabled = enabled, role = Role.Button, onClick = onClick)
            .padding(horizontal = 22.dp, vertical = 14.dp),
        horizontalArrangement = Arrangement.spacedBy(8.dp, Alignment.CenterHorizontally),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        val color = if (!enabled) Vc.TextDisabled else if (primary) Vc.OnAccent else Vc.TextPrimary
        if (icon != null) Icon(icon, null, tint = color, modifier = Modifier.size(18.dp))
        Text(text, style = MaterialTheme.typography.labelLarge, color = color, fontWeight = FontWeight.SemiBold)
    }
}

/** Icon + label + value, like the "Status" row in the reference. */
@Composable
fun StatusItem(icon: ImageVector, tint: Color, label: String, value: String, modifier: Modifier = Modifier) {
    Column(modifier, verticalArrangement = Arrangement.spacedBy(6.dp)) {
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(6.dp)) {
            Icon(icon, null, tint = tint, modifier = Modifier.size(14.dp))
            Text(label, style = MaterialTheme.typography.labelMedium, color = Vc.TextSecondary)
        }
        Text(
            value,
            style = MaterialTheme.typography.titleMedium,
            color = if (value == UNAVAILABLE) Vc.TextDisabled else Vc.TextPrimary,
        )
    }
}

/** Small "Insights" tile. */
@Composable
fun InsightTile(title: String, value: String, modifier: Modifier = Modifier, highlight: Boolean = false) {
    SoftCard(modifier.width(132.dp), radius = 18.dp, padding = 14.dp) {
        Text(title, style = MaterialTheme.typography.labelMedium, color = Vc.TextSecondary)
        Spacer(Modifier.height(6.dp))
        Text(
            value,
            style = MaterialTheme.typography.titleSmall,
            color = if (value == UNAVAILABLE) Vc.TextDisabled else if (highlight) Vc.Accent else Vc.TextPrimary,
        )
    }
}

/** Round chip with a caption underneath (Auto / Dry / Cool / Time-out in the reference). */
@Composable
fun CircleChip(symbol: String, caption: String, selected: Boolean, modifier: Modifier = Modifier) {
    Column(modifier, horizontalAlignment = Alignment.CenterHorizontally, verticalArrangement = Arrangement.spacedBy(8.dp)) {
        Box(
            Modifier
                .size(52.dp)
                .then(if (selected) Modifier.shadow(18.dp, CircleShape, ambientColor = Vc.Accent, spotColor = Vc.Accent) else Modifier)
                .clip(CircleShape)
                .background(
                    if (selected) Brush.linearGradient(listOf(Vc.AccentHighlight, Vc.Accent))
                    else CardGradient,
                )
                .then(if (!selected) Modifier.border(1.dp, Color.White.copy(alpha = 0.07f), CircleShape) else Modifier),
            contentAlignment = Alignment.Center,
        ) {
            Text(
                symbol,
                style = MaterialTheme.typography.titleMedium,
                color = if (selected) Vc.OnAccent else Vc.TextSecondary,
            )
        }
        Text(caption, style = MaterialTheme.typography.labelMedium, color = if (selected) Vc.TextPrimary else Vc.TextSecondary)
    }
}

/** Read-only horizontal slider with a glowing thumb (the "Fan speed" slider in the reference). */
@Composable
fun GlowSlider(fraction: Float?, modifier: Modifier = Modifier) {
    val animated by animateFloatAsState(fraction?.coerceIn(0f, 1f) ?: 0f, tween(motionMs(300)), label = "glowSlider")
    BoxWithConstraints(modifier.fillMaxWidth().height(24.dp)) {
        val thumb = 18.dp
        Box(Modifier.align(Alignment.CenterStart).fillMaxWidth().height(4.dp).clip(CircleShape).background(Vc.Elevated))
        if (fraction != null) {
            Box(
                Modifier
                    .align(Alignment.CenterStart)
                    .fillMaxWidth(animated)
                    .height(4.dp)
                    .clip(CircleShape)
                    .background(Brush.horizontalGradient(listOf(Vc.Accent, Vc.AccentHighlight))),
            )
            Box(
                Modifier
                    .align(Alignment.CenterStart)
                    .offset(x = (maxWidth - thumb) * animated)
                    .size(thumb)
                    .shadow(10.dp, CircleShape, ambientColor = Vc.Accent, spotColor = Vc.Accent)
                    .clip(CircleShape)
                    .background(Vc.Accent),
            )
        }
    }
}

/**
 * The tick dial from the reference (270° sweep, filled ticks in yellow, dark inner disc).
 * A null fraction draws an empty dial and "--".
 */
@Composable
fun TickDial(
    fraction: Float?,
    valueText: String,
    unit: String,
    caption: String,
    startLabel: String,
    endLabel: String,
    modifier: Modifier = Modifier,
    diameter: Dp = 270.dp,
) {
    val animated by animateFloatAsState(fraction?.coerceIn(0f, 1f) ?: 0f, tween(motionMs(400)), label = "dial")
    Box(
        modifier.size(diameter).semantics { contentDescription = "$caption $valueText $unit" },
        contentAlignment = Alignment.Center,
    ) {
        Canvas(Modifier.fillMaxSize()) {
            val c = center
            val outerR = this.size.minDimension / 2f - 14.dp.toPx()
            val count = 60
            for (i in 0..count) {
                val f = i / count.toFloat()
                val a = Math.toRadians(135.0 + 270.0 * f)
                val cosA = cos(a).toFloat()
                val sinA = sin(a).toFloat()
                val long = i % 5 == 0
                val len = if (long) 16.dp.toPx() else 9.dp.toPx()
                val on = fraction != null && f <= animated
                val color = if (on) Vc.Accent.copy(alpha = 0.55f + 0.45f * f) else Vc.TickOff
                drawLine(
                    color,
                    Offset(c.x + (outerR - len) * cosA, c.y + (outerR - len) * sinA),
                    Offset(c.x + outerR * cosA, c.y + outerR * sinA),
                    strokeWidth = if (long) 3.dp.toPx() else 2.dp.toPx(),
                    cap = StrokeCap.Round,
                )
            }
            if (fraction != null) {
                val a = Math.toRadians(135.0 + 270.0 * animated)
                val r = outerR + 9.dp.toPx()
                drawCircle(Vc.Accent, 3.5.dp.toPx(), Offset(c.x + r * cos(a).toFloat(), c.y + r * sin(a).toFloat()))
            }
            val innerR = outerR - 34.dp.toPx()
            drawCircle(Brush.radialGradient(listOf(Color(0xFF1C1D1B), Color(0xFF0D0E0D)), center = c, radius = innerR), innerR, c)
            drawCircle(Color.White.copy(alpha = 0.06f), innerR, c, style = Stroke(1.dp.toPx()))
        }
        Column(horizontalAlignment = Alignment.CenterHorizontally) {
            Row(verticalAlignment = Alignment.Top) {
                Text(
                    valueText,
                    style = MaterialTheme.typography.displayMedium,
                    color = if (valueText == UNAVAILABLE) Vc.TextDisabled else Vc.TextPrimary,
                )
                if (valueText != UNAVAILABLE) {
                    Text(unit, style = MaterialTheme.typography.labelMedium, color = Vc.TextSecondary, modifier = Modifier.padding(top = 10.dp, start = 2.dp))
                }
            }
            Text(caption, style = MaterialTheme.typography.labelMedium, color = Vc.TextSecondary)
        }
        Box(Modifier.fillMaxSize().padding(bottom = 4.dp), contentAlignment = Alignment.BottomCenter) {
            Row(Modifier.fillMaxWidth(0.66f), horizontalArrangement = Arrangement.SpaceBetween) {
                Text(startLabel, style = MaterialTheme.typography.labelMedium, color = Vc.TextSecondary)
                Text(endLabel, style = MaterialTheme.typography.labelMedium, color = Vc.TextSecondary)
            }
        }
    }
}

/** Direction arrow for the next maneuver. Drawn with simple geometry, rotated per maneuver. */
@Composable
fun ManeuverArrow(maneuver: ProviderManeuver?, modifier: Modifier = Modifier, size: Dp = 72.dp, tint: Color = Vc.Accent) {
    val rotation = when (maneuver) {
        ProviderManeuver.TURN_LEFT -> -90f
        ProviderManeuver.TURN_RIGHT -> 90f
        ProviderManeuver.TURN_SLIGHT_LEFT, ProviderManeuver.FORK_LEFT, ProviderManeuver.RAMP_LEFT -> -45f
        ProviderManeuver.TURN_SLIGHT_RIGHT, ProviderManeuver.FORK_RIGHT, ProviderManeuver.RAMP_RIGHT -> 45f
        ProviderManeuver.TURN_SHARP_LEFT -> -135f
        ProviderManeuver.TURN_SHARP_RIGHT -> 135f
        ProviderManeuver.U_TURN_LEFT, ProviderManeuver.U_TURN_RIGHT -> 180f
        else -> 0f
    }
    val animated by animateFloatAsState(rotation, tween(motionMs(250)), label = "arrow")
    Box(
        modifier
            .size(size)
            .clip(CircleShape)
            .background(CardGradient)
            .border(1.dp, CardEdge, CircleShape)
            .semantics { contentDescription = "Next maneuver ${maneuver?.name?.lowercase()?.replace('_', ' ') ?: "none"}" },
        contentAlignment = Alignment.Center,
    ) {
        Canvas(Modifier.size(size * 0.5f).rotate(animated)) {
            val w = this.size.width
            val h = this.size.height
            when (maneuver) {
                ProviderManeuver.DESTINATION -> {
                    drawCircle(tint, radius = w * 0.32f, style = Stroke(w * 0.1f))
                    drawCircle(tint, radius = w * 0.12f)
                }
                ProviderManeuver.ROUNDABOUT_ENTER, ProviderManeuver.ROUNDABOUT_EXIT -> {
                    drawCircle(tint, radius = w * 0.26f, center = Offset(w / 2, h * 0.42f), style = Stroke(w * 0.09f))
                    drawLine(tint, Offset(w / 2, h * 0.68f), Offset(w / 2, h), strokeWidth = w * 0.09f, cap = StrokeCap.Round)
                }
                null, ProviderManeuver.UNKNOWN -> drawLine(Vc.TextDisabled, Offset(w * 0.25f, h / 2), Offset(w * 0.75f, h / 2), strokeWidth = w * 0.09f, cap = StrokeCap.Round)
                else -> {
                    val path = Path().apply {
                        moveTo(w / 2, 0f); lineTo(w * 0.92f, h * 0.45f); lineTo(w * 0.62f, h * 0.45f)
                        lineTo(w * 0.62f, h); lineTo(w * 0.38f, h); lineTo(w * 0.38f, h * 0.45f); lineTo(w * 0.08f, h * 0.45f); close()
                    }
                    drawPath(path, tint)
                }
            }
        }
    }
}

@Composable
fun KeyValueRow(key: String, value: String, modifier: Modifier = Modifier, valueColor: Color? = null) {
    Row(modifier.fillMaxWidth().padding(vertical = 8.dp), horizontalArrangement = Arrangement.SpaceBetween, verticalAlignment = Alignment.CenterVertically) {
        Text(key, style = MaterialTheme.typography.bodyMedium, color = Vc.TextSecondary)
        Spacer(Modifier.width(16.dp))
        Text(value, style = MaterialTheme.typography.bodyMedium, color = valueColor ?: if (value == UNAVAILABLE) Vc.TextDisabled else Vc.TextPrimary)
    }
}

@Composable
fun HairlineDivider(modifier: Modifier = Modifier) {
    Box(modifier.fillMaxWidth().height(1.dp).background(Vc.Divider))
}

/** Bluetooth actions shared by the Home button and the Vehicle screen (permission flow included). */
class BleUiActions(val scanOrRequestPermission: () -> Unit, val permissionDenied: Boolean)

@Composable
fun rememberBleActions(container: AppContainer): BleUiActions {
    val context = LocalContext.current
    var denied by remember { mutableStateOf(false) }
    val launcher = rememberLauncherForActivityResult(ActivityResultContracts.RequestMultiplePermissions()) {
        if (AppPermissions.hasBluetooth(context)) {
            denied = false
            container.ble.refreshAvailability()
            container.ble.startScan()
        } else {
            denied = true
        }
    }
    return BleUiActions(
        scanOrRequestPermission = {
            if (AppPermissions.hasBluetooth(context)) container.ble.startScan() else launcher.launch(AppPermissions.bluetooth)
        },
        permissionDenied = denied,
    )
}
