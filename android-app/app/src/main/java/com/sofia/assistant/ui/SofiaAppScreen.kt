package com.sofia.assistant.ui

import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.outlined.ChatBubbleOutline
import androidx.compose.material.icons.outlined.Lock
import androidx.compose.material.icons.outlined.Shield
import androidx.compose.material.icons.outlined.Tune
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.NavigationBar
import androidx.compose.material3.NavigationBarItem
import androidx.compose.material3.NavigationBarItemDefaults
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.sofia.assistant.ui.theme.SofiaColors
import com.sofia.assistant.vm.FirewallMode
import com.sofia.assistant.vm.SofiaUiState

@Composable
fun SofiaAppScreen(
    state: SofiaUiState,
    onUnlockClick: () -> Unit,
    onLockNow: () -> Unit,
    onSendMessage: (String) -> Unit,
    onVaultQueryChange: (String) -> Unit,
    onAddVaultEntry: (String, String, String) -> Unit,
    onDeleteVaultEntry: (Long) -> Unit,
    onFirewallModeChange: (FirewallMode) -> Unit,
    onAutoLockChange: (Int) -> Unit
) {
    if (!state.unlocked) {
        LockScreen(
            errorText = state.authError,
            onUnlockClick = onUnlockClick
        )
        return
    }

    var selectedTab by remember { mutableIntStateOf(0) }

    Scaffold(
        containerColor = SofiaColors.Background,
        topBar = {
            Surface(
                color = SofiaColors.Background,
                border = BorderStroke(0.5.dp, SofiaColors.Border),
                modifier = Modifier.fillMaxWidth()
            ) {
                Row(
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.SpaceBetween,
                    modifier = Modifier
                        .fillMaxWidth()
                        .padding(horizontal = 18.dp, vertical = 12.dp)
                ) {
                    Row(
                        verticalAlignment = Alignment.CenterVertically,
                        horizontalArrangement = Arrangement.spacedBy(10.dp)
                    ) {
                        Text(
                            text = "SOFIA",
                            color = SofiaColors.TextPrimary,
                            fontSize = 16.sp,
                            fontWeight = FontWeight.SemiBold,
                            letterSpacing = 4.sp
                        )
                        Text(
                            text = state.halState.foldPosture,
                            color = SofiaColors.TextMuted,
                            fontSize = 10.sp,
                            fontFamily = FontFamily.Monospace
                        )
                    }
                    IconButton(onClick = onLockNow, modifier = Modifier.size(34.dp)) {
                        Icon(
                            imageVector = Icons.Outlined.Lock,
                            contentDescription = "Lock Vault",
                            tint = SofiaColors.VaultAmber,
                            modifier = Modifier.size(18.dp)
                        )
                    }
                }
            }
        },
        bottomBar = {
            NavigationBar(
                containerColor = SofiaColors.Surface,
                tonalElevation = 0.dp
            ) {
                val colors = NavigationBarItemDefaults.colors(
                    selectedIconColor = SofiaColors.Accent,
                    selectedTextColor = SofiaColors.Accent,
                    unselectedIconColor = SofiaColors.TextMuted,
                    unselectedTextColor = SofiaColors.TextMuted,
                    indicatorColor = SofiaColors.SurfaceAlt
                )
                NavigationBarItem(
                    selected = selectedTab == 0,
                    onClick = { selectedTab = 0 },
                    icon = { Icon(Icons.Outlined.ChatBubbleOutline, contentDescription = "Chat") },
                    label = { Text("Chat", fontSize = 11.sp) },
                    colors = colors
                )
                NavigationBarItem(
                    selected = selectedTab == 1,
                    onClick = { selectedTab = 1 },
                    icon = { Icon(Icons.Outlined.Shield, contentDescription = "Vault") },
                    label = { Text("Vault", fontSize = 11.sp) },
                    colors = colors
                )
                NavigationBarItem(
                    selected = selectedTab == 2,
                    onClick = { selectedTab = 2 },
                    icon = { Icon(Icons.Outlined.Tune, contentDescription = "Settings") },
                    label = { Text("Settings", fontSize = 11.sp) },
                    colors = colors
                )
            }
        }
    ) { innerPadding ->
        Box(
            modifier = Modifier
                .fillMaxSize()
                .padding(innerPadding)
        ) {
            when (selectedTab) {
                0 -> ChatTab(messages = state.messages, onSend = onSendMessage)
                1 -> VaultTab(
                    entries = state.vaultEntries,
                    query = state.vaultQuery,
                    onQueryChange = onVaultQueryChange,
                    onAddEntry = onAddVaultEntry,
                    onDeleteEntry = onDeleteVaultEntry
                )
                2 -> SettingsTab(
                    state = state,
                    onLockNow = onLockNow,
                    onFirewallModeChange = onFirewallModeChange,
                    onAutoLockChange = onAutoLockChange
                )
            }
        }
    }
}

