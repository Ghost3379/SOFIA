package com.sofia.assistant.ui.theme

import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.darkColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.ui.graphics.Color

object SofiaColors {
    val Background = Color(0xFF000000)      // Pure OLED black
    val Surface = Color(0xFF0D0F13)         // Clean elevated surface
    val SurfaceAlt = Color(0xFF151921)      // Input / subtle card
    val Border = Color(0xFF222834)          // Hairline divider
    val TextPrimary = Color(0xFFF1F5F9)     // High-contrast neutral
    val TextMuted = Color(0xFF8B95A5)       // Low-noise metadata
    val Accent = Color(0xFF38BDF8)          // Restrained math cyan
    val VaultAmber = Color(0xFFF59E0B)      // Hardware/Vault security accent
    val Danger = Color(0xFFEF4444)
}

private val SofiaColorScheme = darkColorScheme(
    primary = SofiaColors.Accent,
    onPrimary = Color(0xFF041017),
    secondary = SofiaColors.VaultAmber,
    onSecondary = Color(0xFF1A1202),
    background = SofiaColors.Background,
    onBackground = SofiaColors.TextPrimary,
    surface = SofiaColors.Surface,
    onSurface = SofiaColors.TextPrimary,
    surfaceVariant = SofiaColors.SurfaceAlt,
    onSurfaceVariant = SofiaColors.TextMuted,
    outline = SofiaColors.Border,
    error = SofiaColors.Danger
)

@Composable
fun SofiaTheme(content: @Composable () -> Unit) {
    MaterialTheme(
        colorScheme = SofiaColorScheme,
        content = content
    )
}

