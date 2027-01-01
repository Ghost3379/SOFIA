package com.sofia.assistant.ui

import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.FilterChip
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.sofia.assistant.ui.theme.SofiaColors
import com.sofia.assistant.vm.FirewallMode
import com.sofia.assistant.vm.SofiaUiState

@Composable
fun SettingsTab(
    state: SofiaUiState,
    onLockNow: () -> Unit,
    onFirewallModeChange: (FirewallMode) -> Unit,
    onAutoLockChange: (Int) -> Unit
) {
    Column(
        verticalArrangement = Arrangement.spacedBy(14.dp),
        modifier = Modifier
            .fillMaxSize()
            .background(SofiaColors.Background)
            .verticalScroll(rememberScrollState())
            .padding(16.dp)
    ) {
        // Section 1: Vault Security
        SectionCard(title = "SECURITY & VAULT") {
            TelemetryRow(
                label = "Keystore",
                value = if (state.strongBoxBacked) "StrongBox Hardware" else "Android TEE"
            )
            TelemetryRow(label = "Cipher", value = "ChaCha20-Poly1305 (RFC 8439)")
            TelemetryRow(label = "Screen Guard", value = "FLAG_SECURE active")

            Spacer(modifier = Modifier.height(10.dp))
            Text("Auto-lock timeout", color = SofiaColors.TextMuted, fontSize = 12.sp)
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                listOf(60 to "1m", 300 to "5m", 900 to "15m").forEach { (sec, label) ->
                    FilterChip(
                        selected = state.autoLockSeconds == sec,
                        onClick = { onAutoLockChange(sec) },
                        label = { Text(label, fontFamily = FontFamily.Monospace, fontSize = 12.sp) }
                    )
                }
            }

            Spacer(modifier = Modifier.height(8.dp))
            Button(
                onClick = onLockNow,
                colors = ButtonDefaults.buttonColors(
                    containerColor = SofiaColors.SurfaceAlt,
                    contentColor = SofiaColors.VaultAmber
                ),
                border = BorderStroke(1.dp, SofiaColors.VaultAmber.copy(alpha = 0.4f)),
                shape = RoundedCornerShape(10.dp),
                modifier = Modifier.fillMaxWidth()
            ) {
                Text("Lock Vault & Wipe RAM Keys")
            }
        }

        // Section 2: Privacy Firewall
        SectionCard(title = "PRIVACY FIREWALL (WEB LOOKUP)") {
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                FirewallMode.entries.forEach { mode ->
                    FilterChip(
                        selected = state.firewallMode == mode,
                        onClick = { onFirewallModeChange(mode) },
                        label = { Text(mode.label, fontSize = 12.sp) }
                    )
                }
            }
            Spacer(modifier = Modifier.height(6.dp))
            Text(
                text = state.firewallMode.summary,
                color = SofiaColors.TextMuted,
                fontSize = 12.sp
            )
            Spacer(modifier = Modifier.height(4.dp))
            Text(
                text = "Stage 1 build carries zero INTERNET permission — web lookup activates in Stage 3.",
                color = SofiaColors.TextMuted,
                fontSize = 11.sp,
                fontFamily = FontFamily.Monospace
            )
        }

        // Section 3: Compact Body HAL Telemetry
        val hal = state.halState
        SectionCard(title = "BODY TELEMETRY (LIVE HAL)") {
            TelemetryRow("Device", hal.deviceModel)
            TelemetryRow("Posture", "${hal.foldPosture} (${hal.hingeAngleDeg.toInt()}°)")
            TelemetryRow(
                "Bluetooth Audio",
                if (hal.btHeadphonesConnected) hal.btDeviceName.ifBlank { "Connected" } else "None"
            )
            TelemetryRow(
                "Battery",
                if (hal.batteryPct >= 0) {
                    "${hal.batteryPct}%${if (hal.charging) " · Charging" else ""}"
                } else "Reading..."
            )
            TelemetryRow(
                "IMU Vibration",
                String.format("%.3f m/s² RMS", hal.imuVibrationRms)
            )
            TelemetryRow(
                "Motion",
                if (hal.gpsSpeedKmh >= 0f) {
                    "${hal.motionContext} (${String.format("%.1f km/h", hal.gpsSpeedKmh)})"
                } else {
                    hal.motionContext
                }
            )
        }
    }
}

@Composable
private fun SectionCard(
    title: String,
    content: @Composable () -> Unit
) {
    Surface(
        color = SofiaColors.Surface,
        border = BorderStroke(1.dp, SofiaColors.Border),
        shape = RoundedCornerShape(14.dp),
        modifier = Modifier.fillMaxWidth()
    ) {
        Column(modifier = Modifier.padding(14.dp)) {
            Text(
                text = title,
                color = SofiaColors.Accent,
                fontSize = 11.sp,
                fontFamily = FontFamily.Monospace,
                fontWeight = FontWeight.SemiBold,
                letterSpacing = 1.2.sp
            )
            Spacer(modifier = Modifier.height(10.dp))
            content()
        }
    }
}

@Composable
private fun TelemetryRow(label: String, value: String) {
    Row(
        horizontalArrangement = Arrangement.SpaceBetween,
        modifier = Modifier
            .fillMaxWidth()
            .padding(vertical = 3.dp)
    ) {
        Text(text = label, color = SofiaColors.TextMuted, fontSize = 13.sp)
        Text(
            text = value,
            color = SofiaColors.TextPrimary,
            fontSize = 13.sp,
            fontFamily = FontFamily.Monospace
        )
    }
}

