package com.sofia.assistant.core

import java.util.Arrays

data class NativeReply(
    val text: String,
    val source: String,
    val shouldLockVault: Boolean,
    val latencyUs: Long
)

data class NativeVaultEntry(
    val id: Long,
    val category: String,
    val createdEpochMs: Long,
    val updatedEpochMs: Long,
    val title: String,
    val content: String
)

data class HalDeviceState(
    val deviceModel: String = "Android",
    val foldPosture: String = "FLAT",
    val hingeAngleDeg: Float = 180f,
    val btHeadphonesConnected: Boolean = false,
    val btDeviceName: String = "",
    val batteryPct: Int = -1,
    val charging: Boolean = false,
    val imuVibrationRms: Float = 0f,
    val gpsSpeedKmh: Float = -1f,
    val motionContext: String = "STATIONARY"
)

class SofiaBridge {
    private var handle: Long = nativeCreate()

    fun unlockVault(vaultPath: String, masterDek: ByteArray): Boolean {
        return try {
            nativeUnlockVault(handle, vaultPath, masterDek)
        } finally {
            Arrays.fill(masterDek, 0.toByte())
        }
    }

    fun lockVault() {
        if (handle != 0L) nativeLockVault(handle)
    }

    fun isUnlocked(): Boolean = handle != 0L && nativeIsUnlocked(handle)

    fun updateDeviceState(state: HalDeviceState) {
        if (handle == 0L) return
        nativeUpdateDeviceState(
            handle,
            state.deviceModel,
            state.foldPosture,
            state.hingeAngleDeg,
            state.btHeadphonesConnected,
            state.btDeviceName,
            state.batteryPct,
            state.charging,
            state.imuVibrationRms,
            state.gpsSpeedKmh,
            state.motionContext
        )
    }

    fun setFirewallMode(mode: Int) {
        if (handle != 0L) nativeSetFirewallMode(handle, mode)
    }

    fun processInput(input: String, nowEpochMs: Long = System.currentTimeMillis()): NativeReply {
        return nativeProcessInput(handle, input, nowEpochMs)
    }

    fun addVaultEntry(
        category: String,
        title: String,
        content: String,
        nowEpochMs: Long = System.currentTimeMillis()
    ): Long {
        return nativeAddVaultEntry(handle, category, title, content, nowEpochMs)
    }

    fun deleteVaultEntry(id: Long): Boolean = nativeDeleteVaultEntry(handle, id)

    fun listVaultEntries(): List<NativeVaultEntry> =
        nativeListVaultEntries(handle)?.toList() ?: emptyList()

    fun searchVault(query: String): List<NativeVaultEntry> =
        nativeSearchVault(handle, query)?.toList() ?: emptyList()

    fun destroy() {
        if (handle != 0L) {
            nativeDestroy(handle)
            handle = 0L
        }
    }

    private external fun nativeCreate(): Long
    private external fun nativeDestroy(handle: Long)
    private external fun nativeUnlockVault(handle: Long, path: String, dek: ByteArray): Boolean
    private external fun nativeLockVault(handle: Long)
    private external fun nativeIsUnlocked(handle: Long): Boolean
    private external fun nativeUpdateDeviceState(
        handle: Long,
        model: String,
        posture: String,
        hingeAngle: Float,
        btConnected: Boolean,
        btName: String,
        batteryPct: Int,
        charging: Boolean,
        imuRms: Float,
        gpsSpeed: Float,
        motionCtx: String
    )
    private external fun nativeSetFirewallMode(handle: Long, mode: Int)
    private external fun nativeProcessInput(handle: Long, input: String, nowMs: Long): NativeReply
    private external fun nativeAddVaultEntry(
        handle: Long,
        category: String,
        title: String,
        content: String,
        nowMs: Long
    ): Long
    private external fun nativeDeleteVaultEntry(handle: Long, id: Long): Boolean
    private external fun nativeListVaultEntries(handle: Long): Array<NativeVaultEntry>?
    private external fun nativeSearchVault(handle: Long, query: String): Array<NativeVaultEntry>?

    companion object {
        init {
            System.loadLibrary("sofia_jni")
        }
    }
}

