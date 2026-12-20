package com.seedlessds.app.emu

import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.fail
import org.junit.Test

/** Characterization tests for extracted pure text/key logic. */
class TextLogicTest {

    @Test
    fun normalizeForSearchGoldens() {
        assertEquals("pokemon", normalizeForSearch("Pokémon"))
        assertEquals("okami", normalizeForSearch("Ōkami"))
        assertEquals("naive", normalizeForSearch("naïve"))
        // Æ has no NFD decomposition; only lowercased. Pinned, not fixed.
        assertEquals("æon", normalizeForSearch("Æon"))
        assertEquals("ａｂｃ", normalizeForSearch("ＡＢＣ"))
        assertEquals("mario kart ds", normalizeForSearch("Mario Kart DS"))
    }

    @Test
    fun parseCheatCodeGoldens() {
        assertArrayEquals(intArrayOf(33554432, 1), parseCheatCode("02000000 00000001"))
        assertArrayEquals(intArrayOf(-559038737, 51966), parseCheatCode("dead-beef cafe"))
        // Values wider than 32 bits truncate via Long.toInt(). Pinned.
        assertArrayEquals(intArrayOf(-1, 0), parseCheatCode("1FFFFFFFF 0"))
        assertArrayEquals(intArrayOf(1, 2, 3, 4), parseCheatCode("1 2\n3 4"))
    }

    @Test
    fun parseCheatCodeRejects() {
        for (bad in listOf("", "02000000", "GGGG 0000", "1 2 3")) {
            try {
                parseCheatCode(bad)
                fail("expected NumberFormatException for: $bad")
            } catch (expected: NumberFormatException) {
            }
        }
    }

    @Test
    fun jstrGoldens() {
        assertEquals("", jstr(null))
        assertEquals("abc", jstr(byteArrayOf(97, 98, 99, 0, 100)))
        assertEquals("abc", jstr("  abc  ".toByteArray(Charsets.UTF_8)))
        assertEquals("Pokémon", jstr("Pokémon".toByteArray(Charsets.UTF_8)))
    }

    @Test
    fun profileKeyDerivation() {
        // String.hashCode is part of the on-disk format contract
        // (profile suffixes, per-game prefs names); pin it through the
        // real derivation, not by asserting hashCode() against itself.
        assertEquals("", Profiles.suffixFor("Default"))
        assertEquals("", Profiles.userSubFor("Default"))
        assertEquals("__63350368", Profiles.suffixFor("Alice"))
        assertEquals("p63350368", Profiles.userSubFor("Alice"))
        assertEquals("__2338445", Profiles.suffixFor("Kids"))
        assertEquals("__2112", Profiles.suffixFor("Aa"))
        // Known hashCode collision: distinct profiles share a suffix.
        // Documented, not fixed.
        assertEquals("__2112", Profiles.suffixFor("BB"))
        assertEquals("__2211858", Profiles.suffixFor("Game"))
        assertEquals("__-1728676293", Profiles.suffixFor("Mario Kart DS"))
        assertEquals("p-1728676293", Profiles.userSubFor("Mario Kart DS"))
        assertEquals("__260660341", Profiles.suffixFor("Pokémon HeartGold"))
        assertEquals("__0", Profiles.suffixFor(""))
        assertEquals("p0", Profiles.userSubFor(""))
    }

    @Test
    fun keyMapKeyFormats() {
        assertEquals("k_4", KeyMap.key(0, 4))
        assertEquals("p1_k_4", KeyMap.key(1, 4))
        assertEquals("p2_k_11", KeyMap.key(2, 11))
        assertEquals("s_1", KeyMap.sKey(0, 1))
        assertEquals("p2_s_1", KeyMap.sKey(2, 1))
    }
}
