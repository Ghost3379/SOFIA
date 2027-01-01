package com.sofia.assistant.vm

import androidx.lifecycle.ViewModel
import androidx.lifecycle.viewModelScope
import com.sofia.assistant.core.HalDeviceState
import com.sofia.assistant.core.NativeVaultEntry
import com.sofia.assistant.core.SofiaBridge
import kotlinx.coroutines.Job
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.launch

data class ChatMessage(
    val id: Long,
    val fromUser: Boolean,
    val text: String,
    val source: String = "",
    val latencyUs: Long = 0L
)

enum class FirewallMode(val code: Int, val label: String, val summary: String) {
    CONFIRM(0, "Confirm", "Show sanitized query before any web lookup"),
    AUTO_SANDBOXED(1, "Auto", "Strip PII and search on low confidence"),
    AIRGAP(2, "Airgap", "Strictly offline, zero outbound requests")
}

data class SofiaUiState(
    val unlocked: Boolean = false,
    val strongBoxBacked: Boolean = false,
    val authError: String? = null,
    val messages: List<ChatMessage> = emptyList(),
    val vaultEntries: List<NativeVaultEntry> = emptyList(),
    val vaultQuery: String = "",
    val firewallMode: FirewallMode = FirewallMode.CONFIRM,
    val autoLockSeconds: Int = 300,
    val halState: HalDeviceState = HalDeviceState()
)

class SofiaViewModel(
    private val bridge: SofiaBridge,
    private val vaultFilePath: String
) : ViewModel() {

    private val _ui = MutableStateFlow(SofiaUiState(unlocked = bridge.isUnlocked()))
    val ui: StateFlow<SofiaUiState> = _ui.asStateFlow()

    private var nextMsgId = 1L
    private var autoLockJob: Job? = null

    fun onDekObtained(dek: ByteArray, strongBoxBacked: Boolean) {
        val ok = bridge.unlockVault(vaultFilePath, dek)
        if (!ok) {
            _ui.value = _ui.value.copy(
                unlocked = false,
                authError = "Vault authentication failed — key mismatch or tampered file."
            )
            return
        }
        val entries = bridge.listVaultEntries()
        val initialMessages = if (_ui.value.messages.isEmpty()) {
            listOf(
                ChatMessage(
                    id = nextMsgId++,
                    fromUser = false,
                    text = "Online. Vault unlocked (${entries.size} ${if (entries.size == 1) "entry" else "entries"}).",
                    source = "SYSTEM"
                )
            )
        } else {
            _ui.value.messages
        }
        _ui.value = _ui.value.copy(
            unlocked = true,
            strongBoxBacked = strongBoxBacked,
            authError = null,
            messages = initialMessages,
            vaultEntries = entries
        )
        resetAutoLockTimer()
    }

    fun onAuthError(message: String) {
        _ui.value = _ui.value.copy(authError = message)
    }

    fun lockVault() {
        autoLockJob?.cancel()
        bridge.lockVault()
        _ui.value = _ui.value.copy(
            unlocked = false,
            vaultEntries = emptyList(),
            authError = null
        )
    }

    fun updateHalState(state: HalDeviceState) {
        bridge.updateDeviceState(state)
        _ui.value = _ui.value.copy(halState = state)
    }

    fun sendMessage(raw: String) {
        val text = raw.trim()
        if (text.isEmpty() || !_ui.value.unlocked) return
        resetAutoLockTimer()

        val userMsg = ChatMessage(id = nextMsgId++, fromUser = true, text = text)
        val reply = bridge.processInput(text)
        val botMsg = ChatMessage(
            id = nextMsgId++,
            fromUser = false,
            text = reply.text,
            source = reply.source,
            latencyUs = reply.latencyUs
        )

        if (reply.shouldLockVault) {
            autoLockJob?.cancel()
            _ui.value = _ui.value.copy(
                unlocked = false,
                messages = _ui.value.messages + userMsg + botMsg,
                vaultEntries = emptyList()
            )
            return
        }

        _ui.value = _ui.value.copy(
            messages = _ui.value.messages + userMsg + botMsg,
            vaultEntries = refreshVaultList(_ui.value.vaultQuery)
        )
    }

    fun updateVaultQuery(query: String) {
        resetAutoLockTimer()
        _ui.value = _ui.value.copy(
            vaultQuery = query,
            vaultEntries = refreshVaultList(query)
        )
    }

    fun addVaultEntry(category: String, title: String, content: String) {
        if (!_ui.value.unlocked) return
        resetAutoLockTimer()
        val cleanContent = content.trim()
        if (cleanContent.isEmpty()) return
        val cleanTitle = title.trim().ifEmpty {
            if (cleanContent.length > 36) cleanContent.take(36) + "..." else cleanContent
        }
        bridge.addVaultEntry(category, cleanTitle, cleanContent)
        _ui.value = _ui.value.copy(vaultEntries = refreshVaultList(_ui.value.vaultQuery))
    }

    fun deleteVaultEntry(id: Long) {
        if (!_ui.value.unlocked) return
        resetAutoLockTimer()
        bridge.deleteVaultEntry(id)
        _ui.value = _ui.value.copy(vaultEntries = refreshVaultList(_ui.value.vaultQuery))
    }

    fun setFirewallMode(mode: FirewallMode) {
        resetAutoLockTimer()
        bridge.setFirewallMode(mode.code)
        _ui.value = _ui.value.copy(firewallMode = mode)
    }

    fun setAutoLockSeconds(seconds: Int) {
        _ui.value = _ui.value.copy(autoLockSeconds = seconds)
        if (_ui.value.unlocked) resetAutoLockTimer()
    }

    private fun refreshVaultList(query: String): List<NativeVaultEntry> {
        val list = if (query.isBlank()) bridge.listVaultEntries() else bridge.searchVault(query)
        return list.reversed()
    }

    private fun resetAutoLockTimer() {
        autoLockJob?.cancel()
        val timeoutSec = _ui.value.autoLockSeconds
        if (timeoutSec <= 0) return
        autoLockJob = viewModelScope.launch {
            delay(timeoutSec * 1000L)
            lockVault()
        }
    }
}

