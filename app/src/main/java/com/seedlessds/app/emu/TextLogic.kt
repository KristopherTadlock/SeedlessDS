package com.seedlessds.app.emu

/**
 * Pure text helpers extracted from the library/cheats screens so they can
 * be unit-tested and shared later. Behaviour is unchanged from the
 * original private functions.
 */

private val LatinDiacritics = Regex("(?<=[A-Za-z])\\p{M}+")

internal fun normalizeForSearch(input: String): String =
    java.text.Normalizer.normalize(input, java.text.Normalizer.Form.NFD)
        .replace(LatinDiacritics, "")
        .lowercase()

internal fun jstr(b: ByteArray?): String {
    if (b == null) return ""
    val n = b.indexOf(0).let { if (it < 0) b.size else it }
    return String(b, 0, n, Charsets.UTF_8).trim()
}

internal fun parseCheatCode(text: String): IntArray {
    val cleaned = text.replace("\n", " ").replace("\r", " ")
    val tokens = cleaned.split(Regex("\\s+")).filter { it.isNotBlank() }
    if (tokens.isEmpty() || tokens.size % 2 != 0) throw NumberFormatException("Invalid format")
    return IntArray(tokens.size) { i ->
        java.lang.Long.valueOf(tokens[i].replace(Regex("[^A-Za-z0-9]"), ""), 16).toInt()
    }
}
