package com.sofia.assistant.hal

import android.Manifest
import android.app.Activity
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.content.pm.PackageManager
import android.hardware.Sensor
import android.hardware.SensorEvent
import android.hardware.SensorEventListener
import android.hardware.SensorManager
import android.location.Location
import android.location.LocationListener
import android.location.LocationManager
import android.media.AudioDeviceInfo
import android.media.AudioManager
import android.os.BatteryManager
import android.os.Build
import androidx.core.content.ContextCompat
import androidx.window.layout.FoldingFeature
import androidx.window.layout.WindowInfoTracker
import com.sofia.assistant.core.HalDeviceState
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.isActive
import kotlinx.coroutines.launch
import kotlin.math.sqrt

/**
 * Live local-only Body HAL publishing real hardware telemetry:
 * - Device model & Z Flip foldable posture (Jetpack WindowManager)
 * - Connected Bluetooth headphones via AudioManager (zero extra BT permissions)
 * - Live IMU vibration RMS (foundation for train/tamper detection)
 * - Battery level & charging state
 * - Optional GPS speed if location permission is granted
 */
class DeviceHalMonitor(
    private val context: Context,
    private val onStateUpdated: (HalDeviceState) -> Unit
) : SensorEventListener, LocationListener {

    private val _state = MutableStateFlow(
        HalDeviceState(deviceModel = "${Build.MANUFACTURER} ${Build.MODEL}".trim())
    )
    val state: StateFlow<HalDeviceState> = _state.asStateFlow()

    private val sensorManager = context.getSystemService(Context.SENSOR_SERVICE) as SensorManager
    private val audioManager = context.getSystemService(Context.AUDIO_SERVICE) as AudioManager
    private val locationManager = context.getSystemService(Context.LOCATION_SERVICE) as? LocationManager

    private var foldJob: Job? = null
    private var pollJob: Job? = null

    private val rmsWindow = FloatArray(20)
    private var rmsIndex = 0
    private var rmsSamples = 0
    private var lastImuPushMs = 0L

    fun start(activity: Activity, scope: CoroutineScope) {
        stop()

        // 1. Fold posture via Jetpack WindowManager (Galaxy Z Flip 7 Flex Mode)
        foldJob = scope.launch(Dispatchers.Main) {
            WindowInfoTracker.getOrCreate(activity)
                .windowLayoutInfo(activity)
                .collect { layoutInfo ->
                    val fold = layoutInfo.displayFeatures.filterIsInstance<FoldingFeature>().firstOrNull()
                    val (posture, angle) = when {
                        fold == null -> "FLAT" to 180f
                        fold.state == FoldingFeature.State.HALF_OPENED &&
                            fold.orientation == FoldingFeature.Orientation.HORIZONTAL -> "FLEX_TABLETOP" to 95f
                        fold.state == FoldingFeature.State.HALF_OPENED -> "FLEX_BOOK" to 110f
                        else -> "FLAT" to 180f
                    }
                    publish(_state.value.copy(foldPosture = posture, hingeAngleDeg = angle))
                }
        }

        // 2. IMU linear acceleration for vibration RMS
        val imu = sensorManager.getDefaultSensor(Sensor.TYPE_LINEAR_ACCELERATION)
            ?: sensorManager.getDefaultSensor(Sensor.TYPE_ACCELEROMETER)
        if (imu != null) {
            sensorManager.registerListener(this, imu, SensorManager.SENSOR_DELAY_NORMAL)
        }

        // 3. Optional GPS speed (strictly only if permission already granted)
        val hasFine = ContextCompat.checkSelfPermission(
            context, Manifest.permission.ACCESS_FINE_LOCATION
        ) == PackageManager.PERMISSION_GRANTED
        val lm = locationManager
        if (hasFine && lm != null) {
            runCatching {
                lm.requestLocationUpdates(
                    LocationManager.GPS_PROVIDER,
                    5000L,
                    5f,
                    this
                )
            }
        }

        // 4. Periodic battery & Bluetooth audio route snapshot
        pollJob = scope.launch(Dispatchers.Default) {
            while (isActive) {
                refreshSystemSnapshot()
                delay(3000L)
            }
        }
    }

    fun stop() {
        foldJob?.cancel()
        foldJob = null
        pollJob?.cancel()
        pollJob = null
        sensorManager.unregisterListener(this)
        runCatching { locationManager?.removeUpdates(this) }
    }

    private fun refreshSystemSnapshot() {
        val batteryIntent = context.registerReceiver(null, IntentFilter(Intent.ACTION_BATTERY_CHANGED))
        val level = batteryIntent?.getIntExtra(BatteryManager.EXTRA_LEVEL, -1) ?: -1
        val scale = batteryIntent?.getIntExtra(BatteryManager.EXTRA_SCALE, 100) ?: 100
        val pct = if (level >= 0 && scale > 0) (level * 100) / scale else -1
        val status = batteryIntent?.getIntExtra(BatteryManager.EXTRA_STATUS, -1) ?: -1
        val charging = status == BatteryManager.BATTERY_STATUS_CHARGING ||
            status == BatteryManager.BATTERY_STATUS_FULL

        val btTypes = setOf(
            AudioDeviceInfo.TYPE_BLUETOOTH_A2DP,
            AudioDeviceInfo.TYPE_BLUETOOTH_SCO,
            AudioDeviceInfo.TYPE_BLE_HEADSET,
            AudioDeviceInfo.TYPE_BLE_SPEAKER
        )
        val btDevice = audioManager.getDevices(AudioManager.GET_DEVICES_OUTPUTS)
            .firstOrNull { it.type in btTypes }

        val updated = _state.value.copy(
            batteryPct = pct,
            charging = charging,
            btHeadphonesConnected = btDevice != null,
            btDeviceName = btDevice?.productName?.toString().orEmpty()
        )
        publish(updated)
    }

    override fun onSensorChanged(event: SensorEvent?) {
        if (event == null || event.values.size < 3) return
        val x = event.values[0]
        val y = event.values[1]
        val z = event.values[2]
        var mag = sqrt(x * x + y * y + z * z)
        if (event.sensor.type == Sensor.TYPE_ACCELEROMETER) {
            mag = kotlin.math.abs(mag - SensorManager.GRAVITY_EARTH)
        }
        rmsWindow[rmsIndex] = mag * mag
        rmsIndex = (rmsIndex + 1) % rmsWindow.size
        if (rmsSamples < rmsWindow.size) rmsSamples++

        val now = System.currentTimeMillis()
        if (now - lastImuPushMs >= 500L && rmsSamples > 0) {
            lastImuPushMs = now
            var sum = 0f
            for (i in 0 until rmsSamples) sum += rmsWindow[i]
            val rms = sqrt(sum / rmsSamples)
            publish(_state.value.copy(imuVibrationRms = rms))
        }
    }

    override fun onAccuracyChanged(sensor: Sensor?, accuracy: Int) = Unit

    override fun onLocationChanged(location: Location) {
        val kmh = if (location.hasSpeed()) location.speed * 3.6f else -1f
        val motion = when {
            kmh >= 25f -> "IN_TRANSIT"
            kmh >= 3f -> "WALKING"
            else -> "STATIONARY"
        }
        publish(_state.value.copy(gpsSpeedKmh = kmh, motionContext = motion))
    }

    private fun publish(newState: HalDeviceState) {
        _state.value = newState
        onStateUpdated(newState)
    }
}

