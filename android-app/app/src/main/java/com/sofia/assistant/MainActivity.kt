package com.sofia.assistant

import android.os.Bundle
import android.view.WindowManager
import androidx.activity.compose.setContent
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.fragment.app.FragmentActivity
import androidx.lifecycle.ViewModel
import androidx.lifecycle.ViewModelProvider
import androidx.lifecycle.lifecycleScope
import com.sofia.assistant.hal.DeviceHalMonitor
import com.sofia.assistant.ui.SofiaAppScreen
import com.sofia.assistant.ui.theme.SofiaTheme
import com.sofia.assistant.vm.SofiaViewModel

class MainActivity : FragmentActivity() {

    private lateinit var viewModel: SofiaViewModel
    private lateinit var halMonitor: DeviceHalMonitor

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        // Prevent screenshots & recent-apps thumbnail leaks
        window.setFlags(
            WindowManager.LayoutParams.FLAG_SECURE,
            WindowManager.LayoutParams.FLAG_SECURE
        )

        val app = application as SofiaApplication
        viewModel = ViewModelProvider(
            this,
            object : ViewModelProvider.Factory {
                @Suppress("UNCHECKED_CAST")
                override fun <T : ViewModel> create(modelClass: Class<T>): T {
                    return SofiaViewModel(app.bridge, app.keyManager.vaultFilePath) as T
                }
            }
        )[SofiaViewModel::class.java]

        halMonitor = DeviceHalMonitor(this) { halState ->
            viewModel.updateHalState(halState)
        }

        setContent {
            SofiaTheme {
                val state by viewModel.ui.collectAsState()
                SofiaAppScreen(
                    state = state,
                    onUnlockClick = { triggerBiometricUnlock() },
                    onLockNow = { viewModel.lockVault() },
                    onSendMessage = { viewModel.sendMessage(it) },
                    onVaultQueryChange = { viewModel.updateVaultQuery(it) },
                    onAddVaultEntry = { cat, title, content ->
                        viewModel.addVaultEntry(cat, title, content)
                    },
                    onDeleteVaultEntry = { viewModel.deleteVaultEntry(it) },
                    onFirewallModeChange = { viewModel.setFirewallMode(it) },
                    onAutoLockChange = { viewModel.setAutoLockSeconds(it) }
                )
            }
        }

        if (!app.bridge.isUnlocked()) {
            triggerBiometricUnlock()
        }
    }

    override fun onStart() {
        super.onStart()
        halMonitor.start(this, lifecycleScope)
    }

    override fun onStop() {
        halMonitor.stop()
        super.onStop()
    }

    private fun triggerBiometricUnlock() {
        val app = application as SofiaApplication
        app.keyManager.authenticateAndObtainDek(
            activity = this,
            onDekReady = { dek ->
                viewModel.onDekObtained(dek, app.keyManager.isStrongBoxBacked)
            },
            onError = { err ->
                viewModel.onAuthError(err)
            }
        )
    }
}

