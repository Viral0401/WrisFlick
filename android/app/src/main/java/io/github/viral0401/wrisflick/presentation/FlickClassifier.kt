package io.github.viral0401.wrisflick.presentation

import android.content.Context
import android.hardware.*
import io.github.viral0401.wrisflick.logic.Direction
import io.github.viral0401.wrisflick.logic.GestureLogic

/**
 * Android adapter: registers sensors, converts the rotation vector to pitch/roll
 * with the platform's own math, and forwards samples to [GestureLogic], which
 * holds all the decision logic.
 */
class FlickClassifier(private val context: Context) : SensorEventListener {

    // === Public callbacks ===
    var onHoverAngle: ((Float) -> Unit)? = null   // radians; we send 4 discrete values
    private var onDirection: ((Direction) -> Unit)? = null

    private val logic = GestureLogic().apply {
        onAim = { aim -> onHoverAngle?.invoke(GestureLogic.ringAngle(aim)) }
        onDirection = { dir -> this@FlickClassifier.fire(dir) }
    }

    fun start(callback: (Direction) -> Unit) {
        onDirection = callback
        rotSensor?.also { sm.registerListener(this, it, 10_000) }
            ?: sm.registerListener(this, rotv!!, 10_000)
        sm.registerListener(this, accel, SensorManager.SENSOR_DELAY_GAME)
    }

    fun stop() {
        onDirection = null
        sm.unregisterListener(this)
    }

    // Call this from a "Calibrate" chip in your UI
    fun calibrateNorth() = logic.calibrateNorth()

    // === Sensors ===
    private val sm = context.getSystemService(Context.SENSOR_SERVICE) as SensorManager
    private val rotSensor = sm.getDefaultSensor(Sensor.TYPE_GAME_ROTATION_VECTOR)
    private val rotv      = sm.getDefaultSensor(Sensor.TYPE_ROTATION_VECTOR)
    private val accel     = sm.getDefaultSensor(Sensor.TYPE_ACCELEROMETER)

    private val R = FloatArray(9)
    private val ori = FloatArray(3)   // [azimuth, pitch, roll]

    private fun fire(dir: Direction) {
        onDirection?.invoke(dir)
    }

    // --- Sensor dispatch ---
    override fun onSensorChanged(e: SensorEvent) {
        when (e.sensor.type) {
            Sensor.TYPE_GAME_ROTATION_VECTOR,
            Sensor.TYPE_ROTATION_VECTOR -> {
                SensorManager.getRotationMatrixFromVector(R, e.values)
                SensorManager.getOrientation(R, ori)
                logic.onOrientation(ori[1], ori[2])  // pitch: flex/extend, roll: radial/ulnar deviation
            }
            Sensor.TYPE_ACCELEROMETER ->
                logic.onAccel(e.timestamp, e.values[0], e.values[1], e.values[2])
        }
    }

    override fun onAccuracyChanged(sensor: Sensor?, accuracy: Int) {}
}
