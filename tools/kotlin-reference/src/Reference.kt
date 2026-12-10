/*
 * Kotlin reference replayer.
 *
 * Feeds a trace (docs/trace-format.md) through the Android app's own logic
 * classes, GestureLogic and TypingState, compiled straight from
 * android/app/src/main/java/.../logic, and writes every output to an
 * expected-output file. Those files are the "golden" answers the C++ core
 * must reproduce.
 *
 * The wiring below mirrors MainActivity + FlickClassifier exactly:
 *   - the trace starts on the CALIBRATION screen with sensors running
 *     (gestures there already change the typing state, as in the app);
 *   - CALIBRATE calibrates and moves to TYPING;
 *   - TAP / CROWN / LONG_PRESS act only on TYPING;
 *   - LONG_PRESS leaves TYPING, which stops the sensors.
 *
 * Usage: reference <in.trace.csv> <out.expected.csv>
 */

import io.github.viral0401.wrisflick.logic.AimDir
import io.github.viral0401.wrisflick.logic.ArcDecoder
import io.github.viral0401.wrisflick.logic.Direction
import io.github.viral0401.wrisflick.logic.GestureLogic
import io.github.viral0401.wrisflick.logic.TypingState
import java.io.File
import kotlin.math.abs
import kotlin.system.exitProcess

private const val ANGLE_TOLERANCE_RAD = 1e-6f  // same tolerance as compare_expected.py

private enum class Screen { CALIBRATION, TYPING, DONE }

private class Replay(private val traceName: String) {
    private val out = StringBuilder()
    private val logic = GestureLogic()
    private var typing = TypingState()
    private var hiIndex = 0
    private var screen = Screen.CALIBRATION
    private var tNs = 0L

    private val r = FloatArray(9)
    private val ori = FloatArray(3)
    var angleChecks = 0; private set
    var angleMismatches = 0; private set
    var ignoredUi = 0; private set

    init {
        out.append("# wrisflick-expected v1\n")
        out.append("# trace=").append(traceName).append('\n')
        out.append("# producer=kotlin-reference\n")
        out.append("t_ns,event,a0,a1,a2,a3\n")

        // Same path as the app: aim -> ring angle -> arc index (MainActivity.onHoverAngle).
        logic.onAim = { aim: AimDir ->
            hiIndex = ArcDecoder.arcIndexForAngle(GestureLogic.ringAngle(aim))
            row("AIM", aim.name, hiIndex.toString())
        }
        logic.onDirection = { dir: Direction ->
            when (dir) {
                Direction.SHAKE -> { row("DELETE"); update(typing.deleteWord(nowMs())) }
                Direction.CENTER -> { row("SELECT"); update(typing.select(hiIndex, nowMs())) }
            }
        }
    }

    private fun nowMs(): Long = Math.floorDiv(tNs, 1_000_000L)

    private fun row(event: String, vararg args: String) {
        out.append(tNs).append(',').append(event)
        for (i in 0 until 4) out.append(',').append(args.getOrElse(i) { "" })
        out.append('\n')
    }

    private fun update(next: TypingState) {
        if (next == typing) return
        typing = next
        row("STATE", typing.typed, typing.codeBuffer,
            typing.candidates.joinToString("|"), typing.selectedIndex.toString())
    }

    fun rotation(qx: Float, qy: Float, qz: Float, qw: Float, refPitch: Float?, refRoll: Float?) {
        if (screen == Screen.DONE) return
        AospOrientation.getRotationMatrixFromVector(r, floatArrayOf(qx, qy, qz, qw))
        AospOrientation.getOrientation(r, ori)
        if (refPitch != null && refRoll != null) {
            angleChecks++
            if (abs(ori[1] - refPitch) > ANGLE_TOLERANCE_RAD || abs(ori[2] - refRoll) > ANGLE_TOLERANCE_RAD) {
                angleMismatches++
            }
        }
        logic.onOrientation(ori[1], ori[2])
        // Continuous values, compared within a tolerance (docs/trace-format.md).
        row("ORI", ori[1].toString(), ori[2].toString(),
            logic.smoothedPitch.toString(), logic.smoothedRoll.toString())
    }

    fun accel(ax: Float, ay: Float, az: Float) {
        if (screen == Screen.DONE) return
        logic.onAccel(tNs, ax, ay, az)
    }

    fun ui(action: String, arg: String) {
        when {
            action == "CALIBRATE" && screen == Screen.CALIBRATION -> {
                logic.calibrateNorth(); screen = Screen.TYPING
            }
            // Not reachable in today's UI; treated as a plain recalibration.
            action == "CALIBRATE" && screen == Screen.TYPING -> logic.calibrateNorth()
            screen != Screen.TYPING -> ignoredUi++
            action == "TAP" -> update(typing.commit(nowMs()))
            action == "CROWN" -> update(typing.cycleCandidate(if (arg.toInt() > 0) 1 else -1))
            action == "LONG_PRESS" -> { update(typing.finish(nowMs())); screen = Screen.DONE }
            else -> ignoredUi++
        }
    }

    fun at(t: Long) { tNs = t }

    fun finish(): String {
        row("SUMMARY", typing.selectCount.toString(), typing.deleteCount.toString(),
            typing.commitCount.toString(),
            "${typing.sessionStartMs ?: ""}-${typing.sessionEndMs ?: ""}")
        return out.toString()
    }
}

private fun fail(msg: String): Nothing {
    System.err.println("reference: $msg")
    exitProcess(2)
}

fun main(args: Array<String>) {
    if (args.size != 2) fail("usage: reference <in.trace.csv> <out.expected.csv>")
    val inFile = File(args[0])
    val lines = inFile.readLines()
    if (lines.firstOrNull() != "# wrisflick-trace v1") fail("${inFile.name}: not a v1 trace")

    val replay = Replay(inFile.name)
    var headerSeen = false
    val unknownKinds = sortedSetOf<String>()

    for ((i, line) in lines.withIndex()) {
        if (line.startsWith("#")) continue
        if (!headerSeen) {
            if (line != "t_ns,kind,v0,v1,v2,v3,v4,v5") fail("${inFile.name}:${i + 1}: bad column header")
            headerSeen = true
            continue
        }
        val c = line.split(',')
        if (c.size != 8) fail("${inFile.name}:${i + 1}: expected 8 fields, got ${c.size}")
        replay.at(c[0].toLong())
        when (c[1]) {
            "ROT" -> replay.rotation(c[2].toFloat(), c[3].toFloat(), c[4].toFloat(), c[5].toFloat(),
                c[6].takeIf { it.isNotEmpty() }?.toFloat(), c[7].takeIf { it.isNotEmpty() }?.toFloat())
            "ACC" -> replay.accel(c[2].toFloat(), c[3].toFloat(), c[4].toFloat())
            "UI" -> replay.ui(c[2], c[3])
            "NOTE" -> {}
            else -> unknownKinds += c[1]   // allowed by the spec; engines ignore them
        }
    }

    File(args[1]).writeText(replay.finish())

    val notes = buildList {
        if (replay.angleChecks > 0) add("angle check ${replay.angleChecks - replay.angleMismatches}/${replay.angleChecks} within 1e-6 rad")
        if (replay.ignoredUi > 0) add("${replay.ignoredUi} UI row(s) ignored (wrong screen)")
        if (unknownKinds.isNotEmpty()) add("ignored kinds: ${unknownKinds.joinToString()}")
    }
    if (notes.isNotEmpty()) System.err.println("${inFile.name}: ${notes.joinToString("; ")}")
    if (replay.angleMismatches > 0) exitProcess(1)
}
