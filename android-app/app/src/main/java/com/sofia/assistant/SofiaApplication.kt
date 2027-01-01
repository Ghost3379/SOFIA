package com.sofia.assistant

import android.app.Application
import com.sofia.assistant.core.SofiaBridge
import com.sofia.assistant.security.VaultKeyManager

class SofiaApplication : Application() {
    lateinit var bridge: SofiaBridge
        private set
    lateinit var keyManager: VaultKeyManager
        private set

    override fun onCreate() {
        super.onCreate()
        bridge = SofiaBridge()
        keyManager = VaultKeyManager(this)
    }

    override fun onTerminate() {
        bridge.lockVault()
        bridge.destroy()
        super.onTerminate()
    }
}

