package io.github.viral0401.wrisflick.logic

/**
 * Everything the typing screen knows, as an immutable value with pure
 * transitions: each user action returns a new state, and the UI only renders it.
 *
 * Moved out of MainActivity unchanged in behavior (including known bugs, e.g.
 * shake deletes the previous word *and* clears the word in progress). Times are
 * passed in, never read from a clock, so replays are deterministic.
 */
data class TypingState(
    val typed: String = "",
    val codeBuffer: String = "",
    val candidates: List<String> = emptyList(),
    val selectedIndex: Int = 0,
    val sessionStartMs: Long? = null,
    val sessionEndMs: Long? = null,
    val selectCount: Int = 0,
    val deleteCount: Int = 0,
    val commitCount: Int = 0,
) {
    private fun ensureSessionStarted(nowMs: Long): TypingState =
        if (sessionStartMs == null) copy(sessionStartMs = nowMs) else this

    /** Clench: add the token for the highlighted group ([arcIndex] 0..3). */
    fun select(arcIndex: Int, nowMs: Long): TypingState {
        val s = ensureSessionStarted(nowMs)
        val token = ArcDecoder.tokenForArcIndex(arcIndex)
        val code = s.codeBuffer + token
        return s.copy(
            codeBuffer = code,
            candidates = ArcDecoder.candidatesFor(code),
            selectedIndex = 0,
            selectCount = s.selectCount + 1,
        )
    }

    /** Shake: delete the last committed word and clear the word in progress. */
    fun deleteWord(nowMs: Long): TypingState {
        val s = ensureSessionStarted(nowMs)
        val parts = s.typed.trimEnd().split(" ")
        return s.copy(
            typed = parts.dropLast(1).joinToString(" "),
            codeBuffer = "",
            candidates = emptyList(),
            selectedIndex = 0,
            deleteCount = s.deleteCount + 1,
        )
    }

    /** Bezel/crown: move through candidates. No-op when there are none. */
    fun cycleCandidate(delta: Int): TypingState =
        if (candidates.isEmpty()) this
        else copy(selectedIndex = (selectedIndex + delta).mod(candidates.size))

    /** Tap: commit the selected candidate (or the raw expansion). */
    fun commit(nowMs: Long): TypingState {
        if (codeBuffer.isEmpty() && candidates.isEmpty()) return this
        val s = ensureSessionStarted(nowMs)

        val commit = s.candidates.getOrNull(s.selectedIndex) ?: ArcDecoder.expand(s.codeBuffer)
        return s.copy(
            typed = s.typed + (if (s.typed.isEmpty()) "" else " ") + commit,
            codeBuffer = "",
            candidates = emptyList(),
            selectedIndex = 0,
            commitCount = s.commitCount + 1,
            sessionEndMs = nowMs,
        )
    }

    /** Long press: end the session. */
    fun finish(nowMs: Long): TypingState =
        if (sessionStartMs != null) copy(sessionEndMs = nowMs) else this

    /** Raw first-letter expansion of the word in progress, e.g. "AGGM". */
    val rawTyped: String
        get() = if (codeBuffer.isNotEmpty()) ArcDecoder.expand(codeBuffer) else ""

    /** Word shown as the prediction for the word in progress. */
    val predicted: String
        get() = when {
            candidates.isNotEmpty() -> candidates[selectedIndex.coerceIn(0, candidates.lastIndex)]
            codeBuffer.isNotEmpty() -> rawTyped
            else -> ""
        }

    /** WPM = ((|T| - 1) / seconds) * (60 / 5), as shown on the summary screen. */
    fun wpm(): Double {
        val start = sessionStartMs
        val end = sessionEndMs
        val durationSec = if (start != null && end != null && end > start) (end - start) / 1000.0 else 0.0
        val chars = typed.length.coerceAtLeast(0)
        return if (durationSec > 0.0 && chars > 1) ((chars - 1) / durationSec) * (60.0 / 5.0) else 0.0
    }
}
