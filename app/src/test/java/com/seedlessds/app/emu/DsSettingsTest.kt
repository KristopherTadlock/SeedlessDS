package com.seedlessds.app.emu

import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * Characterization tests: pin current defaults and packed formats before
 * any extraction. Values are golden — a failure here means a format or
 * default changed, not that the test needs updating.
 */
class DsSettingsTest {

    @After
    fun resetRuntimeControl() {
        SettingsRepo.fastForward = false
    }

    @Test
    fun defaults() {
        val s = DsSettings()
        assertEquals(0, s.frameskipType)
        assertEquals(4, s.frameskipValue)
        assertEquals(2, s.ffwdSpeed)
        assertEquals(1, s.internalRes)
        assertTrue(s.hires3D)
        assertFalse(s.dynamicRes)
        assertTrue(s.soundEnabled)
        assertEquals(3, s.audioLatency)
        assertEquals(10, s.volume)
        assertTrue(s.micEnabled)
        assertEquals("Dra Sapph", s.firmwareNick)
        assertEquals(1, s.firmwareLanguage)
        assertEquals(6, s.bdayMonth)
        assertEquals(6, s.bdayDay)
        assertEquals(1, s.slot2Type)
        assertEquals(0, s.autosaveMode)
        assertTrue(s.cheatsEnabled)
        assertTrue(s.luaEnabled)
        assertTrue(s.backupInSavestates)
        assertEquals("None", s.filter)
        assertEquals(0.45f, s.controllerAlpha, 0f)
        // Literals, not the DualScreenPresets constants: asserting a
        // constant against itself can't fail if the constant changes.
        // ALIGN_CENTER = 1, OFF = 0.
        assertEquals(1, s.singleAlign)
        assertEquals(1, s.singleBottomAlign)
        assertEquals(0, s.dualScreenPreset)
        assertTrue(s.dsSameSize)
        assertTrue(s.zipCaching)
        assertTrue(s.smartEdit)
    }



    @Test
    fun pointColorCurve() {
        val s = DsSettings(gl16bit = true, filter = "None", blend = false)
        assertTrue(s.pointColorCurve)
        assertEquals("compact/Point", s.displayFilter)
        assertFalse(DsSettings(gl16bit = true, filter = "HQ2X").pointColorCurve)
        assertFalse(DsSettings(gl16bit = true, blend = true).pointColorCurve)
        // Without this, dropping the gl16bit conjunct would pass every
        // case above (each false case fails another conjunct).
        assertFalse(DsSettings(filter = "None").pointColorCurve)
        assertEquals("None", DsSettings(filter = "None").displayFilter)
        assertEquals("HQ2X", DsSettings(filter = "HQ2X").displayFilter)
    }

    @Test
    fun packDefaultsGolden() {
        // frameskip 4 | type0->1<<5 | latency 3&3<<8 | ffwd 2<<12 | threads 8<<16
        // | autofire 2<<32 | micLevel 1<<37 | slot2 1<<43 | sound/cheats/mic/
        // backup/hires/lua bits as in DsSettings.pack
        assertEquals(0xE228E082324L, DsSettings().pack(8, false, false))
        assertEquals(0xE228E012324L, DsSettings().pack(1, false, false))
        // fast-forward bit only when not in multiplayer
        assertEquals(0x20000000L, DsSettings().pack(8, true, false) xor DsSettings().pack(8, false, false))
        assertEquals(DsSettings().pack(8, false, false), DsSettings().pack(8, true, true))
    }

    @Test
    fun packMaskingAndFrameskipType() {
        val base = DsSettings().pack(8, false, false)
        // Full-word compares, not masked extractions: extracting with
        // the same mask the code should apply passes even if the code
        // stops masking (the overflow bits land outside the extract).
        assertEquals(base, DsSettings(frameskipValue = 20).pack(8, false, false))
        assertEquals(DsSettings(frameskipValue = 15).pack(8, false, false),
            DsSettings(frameskipValue = 31).pack(8, false, false))
        assertEquals(base, DsSettings(audioLatency = 7).pack(8, false, false))
        assertEquals(base, DsSettings(ffwdSpeed = 18).pack(8, false, false))
        assertEquals(base, DsSettings(autofireSpeed = 10).pack(8, false, false))
        assertEquals(base, DsSettings(micLevel = 5).pack(8, false, false))
        assertEquals(base, DsSettings(slot2Type = 17).pack(8, false, false))
        assertEquals(base, DsSettings().pack(24, false, false))
        assertEquals(1L, (DsSettings(frameskipType = 0).pack(8, false, false) shr 5) and 3L)
        assertEquals(2L, (DsSettings(frameskipType = 1).pack(8, false, false) shr 5) and 3L)
        assertEquals(0L, (DsSettings(frameskipType = 2).pack(8, false, false) shr 5) and 3L)
        // gl16bit is bit 23; bit 51 is pointColorCurve, which gl16bit
        // alone also triggers (filter "None", no blend), so use HQ2X
        // to tell the two bits apart.
        val glOnly = DsSettings(gl16bit = true, filter = "HQ2X").pack(8, false, false)
        assertTrue(glOnly and 0x800000L != 0L)
        assertEquals(0L, glOnly and (1L shl 51))
        assertTrue(DsSettings(gl16bit = true).pack(8, false, false) and (1L shl 51) != 0L)
    }

    @Test
    fun firmwarePacked() {
        assertEquals(0x06060001, DsSettings().firmwarePacked())
        assertEquals(0xFF, DsSettings(firmwareLanguage = 0x1FF, firmwareColor = 0,
            bdayMonth = 0, bdayDay = 0).firmwarePacked())
        // Each field's mask separately; unmasked, the overflow bit
        // would land in the next field.
        assertEquals(0xAB00, DsSettings(firmwareLanguage = 0, firmwareColor = 0x1AB,
            bdayMonth = 0, bdayDay = 0).firmwarePacked())
        assertEquals(0xCD0000, DsSettings(firmwareLanguage = 0, firmwareColor = 0,
            bdayMonth = 0x1CD, bdayDay = 0).firmwarePacked())
        assertEquals(0xEF shl 24, DsSettings(firmwareLanguage = 0, firmwareColor = 0,
            bdayMonth = 0, bdayDay = 0x1EF).firmwarePacked())
    }

    @Test
    fun autosaveInterval() {
        assertEquals(0, DsSettings(autosaveMode = 0).autosaveInterval(false))
        assertEquals(0, DsSettings(autosaveMode = 1).autosaveInterval(false))
        assertEquals(300, DsSettings(autosaveMode = 2).autosaveInterval(false))
        assertEquals(900, DsSettings(autosaveMode = 3).autosaveInterval(false))
        assertEquals(1800, DsSettings(autosaveMode = 4).autosaveInterval(false))
        assertEquals(0, DsSettings(autosaveMode = 5).autosaveInterval(false))
        assertEquals(0, DsSettings(autosaveMode = 4).autosaveInterval(true))
    }

    @Test
    fun frameskipDynamicResMutualExclusion() {
        assertFalse(DsSettings(dynamicRes = true).withFrameskip(1).dynamicRes)
        assertTrue(DsSettings(dynamicRes = true).withFrameskip(0).dynamicRes)
        // withFrameskip must also store the type, not just clear dynamicRes.
        assertEquals(1, DsSettings(dynamicRes = true).withFrameskip(1).frameskipType)
        assertEquals(2, DsSettings().withFrameskip(2).frameskipType)
        val on = DsSettings(frameskipType = 2).withDynamicRes(true)
        assertTrue(on.dynamicRes)
        assertEquals(0, on.frameskipType)
        assertEquals(2, DsSettings(frameskipType = 2).withDynamicRes(false).frameskipType)
    }

    @Test
    fun readFromCoercions() {
        val prefs = FakePrefs(mapOf(
            "_IndependentLcdFit" to true,
            "_ScreenPresetAlign" to 9,
            // In-range and distinct from the default (1) and from what
            // mirroring _ScreenPresetAlign would give: if the bottom key
            // weren't read, this would come back 1 either way, so an
            // out-of-range 9 here (coerced to 1) could never fail.
            "_ScreenPresetBottomAlign" to 2,
            "_FoldSingle" to 3,
            "_DualScreenPreset" to 3,
            "_FirmwareNick" to "12345678901234",
            "_ScreenPresetHorizontal" to 9,
            "_ScreenPresetBottomHorizontal" to 9,
            "_DsIntHorizontal" to 9,
            "_DsExtHorizontal" to 9,
            "_FoldOrder" to 9,
        ))
        val s = SettingsRepo.readFrom(prefs)
        // 9 is outside 0..2, so it coerces to ALIGN_CENTER (1).
        assertEquals(1, s.singleAlign)
        assertEquals(2, s.singleBottomAlign)
        assertEquals(-1, s.fold.single)
        // AUTOMATIC (3) is not accepted from prefs; only 1..2 survive.
        assertEquals(0, s.dualScreenPreset)
        assertEquals("1234567890", s.firmwareNick)
        // Horizontals clamp to 2, distinct from every default (-1/1).
        assertEquals(2, s.singleHorizontal)
        assertEquals(2, s.singleBottomHorizontal)
        assertEquals(2, s.dsIntHorizontal)
        assertEquals(2, s.dsExtHorizontal)
        assertEquals(0, s.fold.order)
        // Bottom align coercion on its own: top is a valid 0, bottom
        // is out of range, so 1 can only come from coercing the
        // bottom value (the 2 above proves the key is read at all).
        val bottomCoerced = SettingsRepo.readFrom(FakePrefs(mapOf(
            "_IndependentLcdFit" to true,
            "_ScreenPresetAlign" to 0,
            "_ScreenPresetBottomAlign" to 9,
        )))
        assertEquals(0, bottomCoerced.singleAlign)
        assertEquals(1, bottomCoerced.singleBottomAlign)
        // In-range values distinct from defaults, proving these keys
        // are read; the coerced results above equal the defaults, so
        // they alone would pass if a key stopped being read.
        val inRange = SettingsRepo.readFrom(FakePrefs(mapOf(
            "_ScreenPresetAlign" to 0,
            "_FoldSingle" to 2,
            "_DualScreenPreset" to 2,
            "_FoldOrder" to 2,
            "_ScreenPresetHorizontal" to 0,
            "_ScreenPresetBottomHorizontal" to 1,
            "_DsIntHorizontal" to 0,
            "_DsExtHorizontal" to 0,
        )))
        assertEquals(0, inRange.singleAlign)
        assertEquals(2, inRange.fold.single)
        assertEquals(2, inRange.dualScreenPreset)
        assertEquals(2, inRange.fold.order)
        assertEquals(0, inRange.singleHorizontal)
        assertEquals(1, inRange.singleBottomHorizontal)
        assertEquals(0, inRange.dsIntHorizontal)
        assertEquals(0, inRange.dsExtHorizontal)
    }

    @Test
    fun readFromDefaultsAndIndependentFallback() {
        val empty = SettingsRepo.readFrom(FakePrefs(emptyMap()))
        assertEquals(DsSettings(), empty)
        // Without _IndependentLcdFit, bottom fit mirrors top fit values.
        val mirrored = SettingsRepo.readFrom(FakePrefs(mapOf(
            "_ScreenPresetFillW" to true,
            "_ScreenPresetFillH" to true,
            "_ScreenPresetAlign" to 0,
        )))
        assertTrue(mirrored.singleBottomFillW)
        assertTrue(mirrored.singleBottomFillH)
        assertEquals(0, mirrored.singleBottomAlign)
        val independent = SettingsRepo.readFrom(FakePrefs(mapOf(
            "_IndependentLcdFit" to true,
            "_ScreenPresetFillW" to true,
            "_ScreenPresetFillH" to true,
        )))
        assertFalse(independent.singleBottomFillW)
        assertFalse(independent.singleBottomFillH)
        // Under independent fit the explicit bottom keys are read.
        val independentExplicit = SettingsRepo.readFrom(FakePrefs(mapOf(
            "_IndependentLcdFit" to true,
            "_ScreenPresetBottomFillW" to true,
            "_ScreenPresetBottomFillH" to true,
        )))
        assertTrue(independentExplicit.singleBottomFillW)
        assertTrue(independentExplicit.singleBottomFillH)
    }
}

/** Minimal SharedPreferences fake for JVM tests. */
class FakePrefs(private val values: Map<String, Any>) :
    android.content.SharedPreferences {
    override fun getAll(): MutableMap<String, *> = HashMap(values)
    override fun getString(key: String, defValue: String?): String? =
        values[key] as? String ?: defValue
    override fun getStringSet(key: String, defValues: MutableSet<String>?): MutableSet<String>? =
        @Suppress("UNCHECKED_CAST") (values[key] as? Set<String>)?.toMutableSet() ?: defValues
    override fun getInt(key: String, defValue: Int): Int = values[key] as? Int ?: defValue
    override fun getLong(key: String, defValue: Long): Long = values[key] as? Long ?: defValue
    override fun getFloat(key: String, defValue: Float): Float = values[key] as? Float ?: defValue
    override fun getBoolean(key: String, defValue: Boolean): Boolean =
        values[key] as? Boolean ?: defValue
    override fun contains(key: String): Boolean = values.containsKey(key)
    override fun edit(): android.content.SharedPreferences.Editor =
        throw UnsupportedOperationException("read-only fake")
    override fun registerOnSharedPreferenceChangeListener(
        listener: android.content.SharedPreferences.OnSharedPreferenceChangeListener?) {}
    override fun unregisterOnSharedPreferenceChangeListener(
        listener: android.content.SharedPreferences.OnSharedPreferenceChangeListener?) {}
}
