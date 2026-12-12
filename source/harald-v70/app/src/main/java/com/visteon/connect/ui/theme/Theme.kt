package com.visteon.connect.ui.theme

import android.provider.Settings
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Shapes
import androidx.compose.material3.Typography
import androidx.compose.material3.darkColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.staticCompositionLocalOf
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalInspectionMode
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.Font
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.visteon.connect.R

object Vc {
    val Background = Color(0xFF080909)
    val Secondary = Color(0xFF111211)
    val Card = Color(0xFF191A18)
    val Elevated = Color(0xFF232420)
    val Accent = Color(0xFFF4C430)
    val AccentHighlight = Color(0xFFFFD95A)
    val OnAccent = Color(0xFF1A1400)
    val TextPrimary = Color(0xFFF5F5F2)
    val TextSecondary = Color(0xFFA2A29D)
    val TextDisabled = Color(0xFF62645F)
    val Divider = Color(0xFF2C2D29)
    val Success = Color(0xFF43C983)
    val Warning = Color(0xFFF5A524)
    val Critical = Color(0xFFEF5350)
    val TickOff = Color(0xFF3A3B38)
    val CardTop = Color(0xFF222321)
    val CardBottom = Color(0xFF141513)
}

val Manrope = FontFamily(
    Font(R.font.manrope_extralight, FontWeight.ExtraLight),
    Font(R.font.manrope_light, FontWeight.Light),
    Font(R.font.manrope_regular, FontWeight.Normal),
    Font(R.font.manrope_medium, FontWeight.Medium),
    Font(R.font.manrope_semibold, FontWeight.SemiBold),
    Font(R.font.manrope_bold, FontWeight.Bold),
)

private fun style(size: Int, weight: FontWeight, line: Int, tracking: Double = 0.0) =
    TextStyle(fontFamily = Manrope, fontSize = size.sp, fontWeight = weight, lineHeight = line.sp, letterSpacing = tracking.sp)

private val VcTypography = Typography(
    displayLarge = style(104, FontWeight.ExtraLight, 108, -3.0),
    displayMedium = style(56, FontWeight.ExtraLight, 60, -1.0),
    displaySmall = style(40, FontWeight.Light, 44, -0.5),
    headlineLarge = style(30, FontWeight.Medium, 36, -0.3),
    headlineMedium = style(24, FontWeight.Medium, 30),
    headlineSmall = style(20, FontWeight.Medium, 26),
    titleLarge = style(18, FontWeight.SemiBold, 24),
    titleMedium = style(16, FontWeight.SemiBold, 22),
    titleSmall = style(14, FontWeight.SemiBold, 20),
    bodyLarge = style(16, FontWeight.Normal, 24),
    bodyMedium = style(14, FontWeight.Normal, 21),
    bodySmall = style(13, FontWeight.Normal, 19),
    labelLarge = style(14, FontWeight.SemiBold, 20, 0.2),
    labelMedium = style(12, FontWeight.Medium, 16, 0.4),
    labelSmall = style(11, FontWeight.SemiBold, 14, 1.2),
)

private val VcColors = darkColorScheme(
    primary = Vc.Accent,
    onPrimary = Vc.OnAccent,
    primaryContainer = Vc.Elevated,
    onPrimaryContainer = Vc.AccentHighlight,
    secondary = Vc.AccentHighlight,
    onSecondary = Vc.OnAccent,
    background = Vc.Background,
    onBackground = Vc.TextPrimary,
    surface = Vc.Secondary,
    onSurface = Vc.TextPrimary,
    surfaceVariant = Vc.Card,
    onSurfaceVariant = Vc.TextSecondary,
    surfaceContainer = Vc.Card,
    surfaceContainerHigh = Vc.Elevated,
    surfaceContainerHighest = Vc.Elevated,
    surfaceContainerLow = Vc.Secondary,
    outline = Vc.Divider,
    outlineVariant = Vc.Divider,
    error = Vc.Critical,
    onError = Vc.TextPrimary,
)

private val VcShapes = Shapes(
    small = RoundedCornerShape(12.dp),
    medium = RoundedCornerShape(20.dp),
    large = RoundedCornerShape(28.dp),
    extraLarge = RoundedCornerShape(36.dp),
)

/** Animation multiplier: 0 when the user disabled system animations (reduced motion). */
val LocalMotionScale = staticCompositionLocalOf { 1f }

@Composable
fun VisteonTheme(content: @Composable () -> Unit) {
    val context = LocalContext.current
    val motion = if (LocalInspectionMode.current) 1f else runCatching {
        Settings.Global.getFloat(context.contentResolver, Settings.Global.ANIMATOR_DURATION_SCALE, 1f)
    }.getOrDefault(1f)
    CompositionLocalProvider(LocalMotionScale provides motion) {
        MaterialTheme(colorScheme = VcColors, typography = VcTypography, shapes = VcShapes, content = content)
    }
}

/** 150–350 ms ordinary transitions, collapsed to 0 for reduced motion. */
@Composable
fun motionMs(base: Int): Int = (base * LocalMotionScale.current).toInt()
