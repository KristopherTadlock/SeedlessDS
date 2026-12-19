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
        assertEquals(DualScreenPresets.ALIGN_CENTER, s.singleAlign)
        assertEquals(DualScreenPresets.OFF, s.dualScreenPreset)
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
        assertEquals(base, DsSettings(frameskipValue = 20).pack(8, false, false))
        assertEquals(15L, DsSettings(frameskipValue = 31).pack(8, false, false) and 15L)
        assertEquals(3L, (DsSettings(audioLatency = 7).pack(8, false, false) shr 8) and 3L)
        assertEquals(1L, (DsSettings(frameskipType = 0).pack(8, false, false) shr 5) and 3L)
        assertEquals(2L, (DsSettings(frameskipType = 1).pack(8, false, false) shr 5) and 3L)
        assertEquals(0L, (DsSettings(frameskipType = 2).pack(8, false, false) shr 5) and 3L)
        assertTrue(DsSettings(gl16bit = true).pack(8, false, false) and (1L shl 51) != 0L)
    }

    @Test
    fun firmwarePacked() {
        assertEquals(0x06060001, DsSettings().firmwarePacked())
        assertEquals(0xFF, DsSettings(firmwareLanguage = 0x1FF, firmwareColor = 0,
            bdayMonth = 0, bdayDay = 0).firmwarePacked())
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
        val on = DsSettings(frameskipType = 2).withDynamicRes(true)
        assertTrue(on.dynamicRes)
        assertEquals(0, on.frameskipType)
        assertEquals(2, DsSettings(frameskipType = 2).withDynamicRes(false).frameskipType)
    }

    @Test
    fun readFromCoercions() {
        val prefs = FakePrefs(mapOf(
            "_SinglePresetAlign" to 9,
            "_ScreenPresetAlign" to 9,
            "_FoldSingle" to 3,
            "_DualScreenPreset" to 3,
            "_FirmwareNick" to "12345678901234",
        ))
        val s = SettingsRepo.readFrom(prefs)
        assertEquals(DualScreenPresets.ALIGN_CENTER, s.singleAlign)
        assertEquals(-1, s.fold.single)
        // AUTOMATIC (3) is not accepted from prefs; only 1..2 survive.
        assertEquals(DualScreenPresets.OFF, s.dualScreenPreset)
        assertEquals("1234567890", s.firmwareNick)
    }

    @Test
    fun readFromDefaultsAndIndependentFallback() {
        val empty = SettingsRepo.readFrom(FakePrefs(emptyMap()))
        assertEquals(DsSettings(), empty)
        // Without _IndependentLcdFit, bottom fit mirrors top fit values.
        val mirrored = SettingsRepo.readFrom(FakePrefs(mapOf(
            "_ScreenPresetFillW" to true,
            "_ScreenPresetAlign" to 0,
        )))
        assertTrue(mirrored.singleBottomFillW)
        assertEquals(0, mirrored.singleBottomAlign)
        val independent = SettingsRepo.readFrom(FakePrefs(mapOf(
            "_IndependentLcdFit" to true,
            "_ScreenPresetFillW" to true,
        )))
        assertFalse(independent.singleBottomFillW)
    }

    @Test
    fun hashCodeKeyDerivationGoldens() {
        // Java String.hashCode is part of the on-disk format contract
        // (profile suffixes, per-game prefs names). Pin it.
        assertEquals(63350368, "Alice".hashCode())
        assertEquals(2338445, "Kids".hashCode())
        assertEquals(2112, "Aa".hashCode())
        assertEquals(2112, "BB".hashCode()) // known collision, documented not fixed
        assertEquals(2211858, "Game".hashCode())
        assertEquals(-1728676293, "Mario Kart DS".hashCode())
        assertEquals(260660341, "Pokémon HeartGold".hashCode())
        assertEquals(0, "".hashCode())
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
