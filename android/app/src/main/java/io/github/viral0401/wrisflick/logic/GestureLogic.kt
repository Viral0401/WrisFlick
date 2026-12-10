package io.github.viral0401.wrisflick.logic

import kotlin.math.*

enum class Direction { CENTER, SHAKE }   // CENTER = "select", SHAKE = "delete"

/** Aim state. NEUTRAL is only the initial value; it is never emitted. */
enum class AimDir { NEUTRAL, UP, DOWN, LEFT, RIGHT }

/**
 * Platform-independent gesture logic: wrist pitch/roll to 4 aim directions, and
 * accelerometer magnitude to clench (select) and shake (delete).
 *
 * Moved verbatim out of FlickClassifier so it has no Android dependencies. That
 * lets the Kotlin reference tool (tools/kotlin-reference) run *this exact code*
 * on replay traces on any JVM. Behavior is intentionally unchanged, including
 * known bugs; fixes come later with tests.
 *
 * Not thread-safe: call from one thread (the sensor callback thread).
 */
class GestureLogic {

    // === Outputs ===
    var onAim: ((AimDir) -> Unit)? = null           // fired only when the aim changes
    var onDirection: ((Direction) -> Unit)? = null  // select / delete gestures

    // Call this from a "Calibrate" chip in your UI
    fun calibrateNorth() {
        basePitch = pitchSmooth
        baseRoll  = rollSmooth
    }

    // === Orientation: pitch/roll relative to neutral pose ===
    private var pitchSmooth = 0f
    private var rollSmooth  = 0f
    private var orientInit  = false

    /** Read-only views of the filter state, for replay tests and debugging. */
    val smoothedPitch: Float get() = pitchSmooth
    val smoothedRoll: Float get() = rollSmooth

    // Saved neutral pose (set on calibrate)
    private var basePitch = 0f
    private var baseRoll  = 0f

    // Smoothing & thresholds (tuned for wrist-only bends)
    private val ORIENT_ALPHA = 0.25f      // smoothing (higher → snappier)
    private val PITCH_THRESH = 0.12f      // rad ≈ 7° up/down
    private val ROLL_THRESH  = 0.12f      // rad ≈ 7° left/right
    private val MIN_CHANGE   = 0.06f      // rad ≈ 3.5° dead zone near neutral

    private var lastAim = AimDir.NEUTRAL

    // === "Clench" detection (accelerometer burst) ===
    private var lastAccelNs = 0L
    private var clenchStartNs = 0L
    private var clenchPeak = 0f
    private var inClenchWindow = false
    private var clenchCooldownUntil = 0L

    // thresholds (tune based on feel)
    // NOTE: the "g" figures in these comments are wrong (gravity is 9.81 m/s²,
    // so 10f ≈ 1.02 g); left as-is until the bug-fix step.
    private val CLENCH_START_THRESH = 10f        // ~1.4 g: start clench window
    private val CLENCH_PEAK_THRESH  = 14f        // ~1.7 g: consider it a real clench
    private val CLENCH_WINDOW_NS    = 150_000_000L // 150 ms
    private val CLENCH_COOLDOWN_NS  = 300_000_000L // 300 ms between clench events

    // Shake-to-delete (stronger / repeated movement)
    private var shakeEnergy = 0f
    private val SHAKE_ACCEL_THRESH = 16f    // ~2.4 g
    private val SHAKE_ENERGY_THRESH = 18f   // integrated energy threshold

    private fun fire(dir: Direction) {
        onDirection?.invoke(dir)
    }

    // --------- 1) ORIENTATION → 4 DISCRETE DIRECTIONS ---------
    /** [rawPitch], [rawRoll]: radians, as from Android's SensorManager.getOrientation. */
    fun onOrientation(rawPitch: Float, rawRoll: Float) {
        if (!orientInit) {
            pitchSmooth = rawPitch
            rollSmooth  = rawRoll
            orientInit  = true
        } else {
            pitchSmooth += ORIENT_ALPHA * (rawPitch - pitchSmooth)
            rollSmooth  += ORIENT_ALPHA * (rawRoll  - rollSmooth)
        }

        val dPitch = pitchSmooth - basePitch
        val dRoll  = rollSmooth  - baseRoll

        // Small movement → stay NEUTRAL (no snap change)
        if (abs(dPitch) < MIN_CHANGE && abs(dRoll) < MIN_CHANGE) {
            return
        }

        val newAim: AimDir = if (abs(dPitch) >= abs(dRoll)) {
            // Vertical wrist bend dominates
            when {
                dPitch <= -PITCH_THRESH -> AimDir.UP      // extend wrist (top edge away)
                dPitch >=  PITCH_THRESH -> AimDir.DOWN    // flex wrist (bottom edge away)
                else -> lastAim
            }
        } else {
            // Horizontal wrist bend dominates
            when {
                dRoll >=  ROLL_THRESH  -> AimDir.RIGHT     // bend toward thumb side
                dRoll <= -ROLL_THRESH  -> AimDir.LEFT      // bend toward little-finger side
                else -> lastAim
            }
        }

        if (newAim == lastAim) return
        lastAim = newAim

        onAim?.invoke(newAim)
    }

    // --------- 2) ACCEL: CLENCH → SELECT, SHAKE → DELETE ---------
    /** [timestampNs]: monotonic ns. Accel in m/s², gravity included (Android convention). */
    fun onAccel(timestampNs: Long, ax: Float, ay: Float, az: Float) {
        val aMag = sqrt(ax*ax + ay*ay + az*az)

        val now = timestampNs
        if (lastAccelNs == 0L) lastAccelNs = now

        // --- Clench detection (quick, strong bump) ---
        if (!inClenchWindow && now >= clenchCooldownUntil && aMag > CLENCH_START_THRESH) {
            // Start a clench window
            inClenchWindow = true
            clenchStartNs = now
            clenchPeak = aMag
        } else if (inClenchWindow) {
            // Update peak
            clenchPeak = max(clenchPeak, aMag)
            val elapsed = now - clenchStartNs

            val endWindow = elapsed > CLENCH_WINDOW_NS || aMag < 9f // roughly back near 1 g
            if (endWindow) {
                if (clenchPeak >= CLENCH_PEAK_THRESH) {
                    // Treat this as "close wrist / clench" → SELECT current direction
                    fire(Direction.CENTER)
                    clenchCooldownUntil = now + CLENCH_COOLDOWN_NS
                }
                inClenchWindow = false
                clenchPeak = 0f
            }
        }

        // --- Shake-to-delete (stronger, repeated) ---
        if (aMag > SHAKE_ACCEL_THRESH) {
            shakeEnergy += (aMag - SHAKE_ACCEL_THRESH)
            if (shakeEnergy > SHAKE_ENERGY_THRESH) {
                fire(Direction.SHAKE)
                shakeEnergy = 0f
            }
        } else {
            shakeEnergy *= 0.9f
        }

        lastAccelNs = now
    }

    companion object {
        /** Map an aim to its fixed ring angle (radians, 0 = top, clockwise). */
        fun ringAngle(aim: AimDir): Float = when (aim) {
            AimDir.UP    -> 0f                                 // top
            AimDir.RIGHT -> (Math.PI / 2).toFloat()            // right
            AimDir.DOWN  -> Math.PI.toFloat()                  // bottom
            AimDir.LEFT  -> (-Math.PI / 2).toFloat()           // left
            AimDir.NEUTRAL -> 0f
        }
    }
}
