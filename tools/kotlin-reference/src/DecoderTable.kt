/*
 * Writes the decoder's answer for every code of length 1..7 over tokens A..D
 * (4 + 16 + ... + 16384 = 21,844 codes), using the app's own ArcDecoder.
 * The C++ port must reproduce this table exactly (no floats involved).
 *
 * Usage: DecoderTableKt <out.csv>
 */

import io.github.viral0401.wrisflick.logic.ArcDecoder
import java.io.File

private const val MAX_LEN = 7

fun main(args: Array<String>) {
    require(args.size == 1) { "usage: DecoderTableKt <out.csv>" }
    val sb = StringBuilder()
    sb.append("# wrisflick-decoder-table v1\n")
    sb.append("# producer=kotlin-reference\n")
    sb.append("# every code of length 1..$MAX_LEN over tokens A..D; candidates joined by |\n")
    sb.append("code,raw,candidates\n")

    fun visit(prefix: String) {
        if (prefix.isNotEmpty()) {
            sb.append(prefix).append(',')
                .append(ArcDecoder.expand(prefix)).append(',')
                .append(ArcDecoder.candidatesFor(prefix).joinToString("|")).append('\n')
        }
        if (prefix.length == MAX_LEN) return
        for (t in 'A'..'D') visit(prefix + t)
    }
    visit("")
    File(args[0]).writeText(sb.toString())
}
