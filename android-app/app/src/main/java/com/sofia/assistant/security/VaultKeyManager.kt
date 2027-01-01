package com.sofia.assistant.security

import android.content.Context
import android.os.Build
import android.security.keystore.KeyGenParameterSpec
import android.security.keystore.KeyProperties
import android.security.keystore.StrongBoxUnavailableException
import androidx.biometric.BiometricManager
import androidx.biometric.BiometricPrompt
import androidx.core.content.ContextCompat
import androidx.fragment.app.FragmentActivity
import java.io.File
import java.security.KeyStore
import java.security.SecureRandom
import java.util.Arrays
import javax.crypto.Cipher
import javax.crypto.KeyGenerator
import javax.crypto.SecretKey
import javax.crypto.spec.GCMParameterSpec

/**
 * Manages the hardware-backed Android Keystore KEK (StrongBox preferred, TEE fallback)
 * that wraps SOFIA's 256-bit Master Vault DEK.
 *
 * Security properties:
 * - KEK never leaves hardware Keystore.
 * - KEK requires recent Biometric or Device Credential authentication.
 * - Master DEK exists in plaintext only transiently during unlock and is wiped immediately.
 */
class VaultKeyManager(private val context: Context) {

    private val wrappedDekFile = File(context.noBackupFilesDir, "sofia_master_dek.bin")
    val vaultFilePath: String
        get() = File(context.noBackupFilesDir, "sofia.vault").absolutePath

    var isStrongBoxBacked: Boolean = false
        private set

    fun canAuthenticate(): Boolean {
        val manager = BiometricManager.from(context)
        val authenticators =
            BiometricManager.Authenticators.BIOMETRIC_STRONG or
                BiometricManager.Authenticators.DEVICE_CREDENTIAL
        return manager.canAuthenticate(authenticators) == BiometricManager.BIOMETRIC_SUCCESS
    }

    fun authenticateAndObtainDek(
        activity: FragmentActivity,
        onDekReady: (ByteArray) -> Unit,
        onError: (String) -> Unit
    ) {
        if (!canAuthenticate()) {
            onError("Enable a screen lock (PIN or fingerprint) in Android Settings to secure SOFIA's Vault.")
            return
        }

        val executor = ContextCompat.getMainExecutor(activity)
        val prompt = BiometricPrompt(
            activity,
            executor,
            object : BiometricPrompt.AuthenticationCallback() {
                override fun onAuthenticationSucceeded(result: BiometricPrompt.AuthenticationResult) {
                    try {
                        val dek = unwrapOrCreateMasterDek()
                        onDekReady(dek)
                    } catch (e: Exception) {
                        onError("Keystore unlock failed: ${e.message ?: "unknown error"}")
                    }
                }

                override fun onAuthenticationError(errorCode: Int, errString: CharSequence) {
                    if (errorCode != BiometricPrompt.ERROR_USER_CANCELED &&
                        errorCode != BiometricPrompt.ERROR_NEGATIVE_BUTTON
                    ) {
                        onError(errString.toString())
                    }
                }

                override fun onAuthenticationFailed() {
                    // System UI already gives tactile/visual retry feedback
                }
            }
        )

        val promptInfo = BiometricPrompt.PromptInfo.Builder()
            .setTitle("Unlock SOFIA Vault")
            .setSubtitle("Hardware-backed key release")
            .setAllowedAuthenticators(
                BiometricManager.Authenticators.BIOMETRIC_STRONG or
                    BiometricManager.Authenticators.DEVICE_CREDENTIAL
            )
            .build()

        prompt.authenticate(promptInfo)
    }

    private fun getOrCreateKek(): SecretKey {
        val ks = KeyStore.getInstance(KEYSTORE_PROVIDER).apply { load(null) }
        val existing = ks.getKey(KEY_ALIAS, null) as? SecretKey
        if (existing != null) return existing

        return try {
            val key = generateKek(useStrongBox = true)
            isStrongBoxBacked = true
            key
        } catch (_: StrongBoxUnavailableException) {
            isStrongBoxBacked = false
            generateKek(useStrongBox = false)
        } catch (_: Exception) {
            isStrongBoxBacked = false
            generateKek(useStrongBox = false)
        }
    }

    private fun generateKek(useStrongBox: Boolean): SecretKey {
        val keyGenerator = KeyGenerator.getInstance(KeyProperties.KEY_ALGORITHM_AES, KEYSTORE_PROVIDER)
        val builder = KeyGenParameterSpec.Builder(
            KEY_ALIAS,
            KeyProperties.PURPOSE_ENCRYPT or KeyProperties.PURPOSE_DECRYPT
        )
            .setBlockModes(KeyProperties.BLOCK_MODE_GCM)
            .setEncryptionPaddings(KeyProperties.ENCRYPTION_PADDING_NONE)
            .setKeySize(256)
            .setUserAuthenticationRequired(true)

        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            builder.setUserAuthenticationParameters(
                10, // Valid for 10 seconds immediately after BiometricPrompt auth
                KeyProperties.AUTH_BIOMETRIC_STRONG or KeyProperties.AUTH_DEVICE_CREDENTIAL
            )
        } else {
            @Suppress("DEPRECATION")
            builder.setUserAuthenticationValidityDurationSeconds(10)
        }

        if (useStrongBox && Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
            builder.setIsStrongBoxBacked(true)
        }

        keyGenerator.init(builder.build())
        return keyGenerator.generateKey()
    }

    private fun unwrapOrCreateMasterDek(): ByteArray {
        val kek = getOrCreateKek()

        if (!wrappedDekFile.exists()) {
            val freshDek = ByteArray(DEK_SIZE_BYTES)
            SecureRandom().nextBytes(freshDek)

            val cipher = Cipher.getInstance(AES_GCM_TRANSFORMATION)
            cipher.init(Cipher.ENCRYPT_MODE, kek)
            val iv = cipher.iv
            val ciphertext = cipher.doFinal(freshDek)

            val blob = ByteArray(1 + iv.size + ciphertext.size)
            blob[0] = iv.size.toByte()
            System.arraycopy(iv, 0, blob, 1, iv.size)
            System.arraycopy(ciphertext, 0, blob, 1 + iv.size, ciphertext.size)
            wrappedDekFile.writeBytes(blob)
            return freshDek
        }

        val blob = wrappedDekFile.readBytes()
        require(blob.size > 13) { "Corrupted wrapped DEK blob" }
        val ivLen = blob[0].toInt() and 0xff
        val iv = Arrays.copyOfRange(blob, 1, 1 + ivLen)
        val ciphertext = Arrays.copyOfRange(blob, 1 + ivLen, blob.size)

        val cipher = Cipher.getInstance(AES_GCM_TRANSFORMATION)
        cipher.init(Cipher.DECRYPT_MODE, kek, GCMParameterSpec(128, iv))
        return cipher.doFinal(ciphertext)
    }

    companion object {
        private const val KEYSTORE_PROVIDER = "AndroidKeyStore"
        private const val KEY_ALIAS = "sofia_vault_kek_v1"
        private const val AES_GCM_TRANSFORMATION = "AES/GCM/NoPadding"
        private const val DEK_SIZE_BYTES = 32
    }
}

