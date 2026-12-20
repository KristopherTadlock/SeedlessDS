package com.seedlessds.app.emu


data class DsSettings(
    val frameskipType: Int = 0,
    val frameskipValue: Int = 4,
    val frameskipSafe: Boolean = false,
    val ffwdSpeed: Int = 2,
    val internalRes: Int = 1,
    val hires3D: Boolean = true,
    val dynamicRes: Boolean = false,
    val gl16bit: Boolean = false,
    val disableEdgeMarking: Boolean = false,
    val fixMainScreen: Boolean = false,
    val threaded3D: Boolean = false,
    val blend: Boolean = false,
    val soundEnabled: Boolean = true,
    val audioLatency: Int = 3,
    val volume: Int = 10,
    val micEnabled: Boolean = true,
    val micLevel: Int = 1,
    val firmwareNick: String = "Dra Sapph",
    val firmwareLanguage: Int = 1,
    val firmwareColor: Int = 0,
    val bdayMonth: Int = 6,
    val bdayDay: Int = 6,
    val slot2Type: Int = 1,
    val rtcSystemTime: Boolean = false,
    val showFps: Boolean = false,
    val showScale: Boolean = false,
    val autosaveMode: Int = 0,
    val autofireSpeed: Int = 2,
    val cheatsEnabled: Boolean = true,
    val luaEnabled: Boolean = true,
    val rawSavFormat: Boolean = false,
    val backupInSavestates: Boolean = true,
    val ignoreGamecardLimit: Boolean = false,
    val autoTrim: Boolean = false,
    val preloadRoms: Boolean = false,
    val filter: String = "None",
    val controllerAlpha: Float = 0.45f,
    val hapticFeedback: Boolean = false,
    val showStartSelect: Boolean = true,
    val hideControlsWithGamepad: Boolean = false,
    val swapScreens: Boolean = false,
    val singleScreen: Boolean = false,
    val singleBottom: Boolean = false,
    val padStyle: Int = 0,
    val screenLayout: Int = 0,
    val screenLayout2: Int = 2,
    val rotationMode: Int = 0,
    val extraFunc1: Int = 0,
    val extraFunc2: Int = 0,
    val extraFunc3: Int = 0,
    val touchThrough: Boolean = false,
    val lowLatency: Boolean = false,
    val noDiagonals: Boolean = false,
    val slideFaceButtons: Boolean = false,
    val appLogFile: Boolean = false,
    val menuButtonPos: Int = 0,
    val dpadModifier: Float = 1.6f,
    val buttonModifier: Float = 1.6f,
    val fastForwardToggle: Boolean = true,
    val showFfwdIndicator: Boolean = true,
    val rumbleDev: Int = 2,
    val analogStickMode: Int = -1,
    val analogTriggers: Boolean = true,
    val analogTouch: Boolean = false,
    val analogDeadzone: Float = 0.05f,
    val disableMapped: Boolean = false,
    val disableBackButton: Boolean = false,
    val loadNeedsConfirm: Boolean = false,
    val overwriteNeedsConfirm: Boolean = true,
    val fpsTransparent: Boolean = true,
    val extDisplayType: Int = 2,
    val extDisplayScreen: Int = 1,
    val extDisplayBorder: Int = 0,

    val extDisplayDelay: Int = 1,
    val integerScale: Boolean = false,
    val singleRatio: Int = -1,
    val singleInteger: Boolean = false,
    val singleFillW: Boolean = false,
    val singleBottomFillW: Boolean = false,
    val singleFillH: Boolean = false,
    val singleBottomFillH: Boolean = false,
    val singleAlign: Int = DualScreenPresets.ALIGN_CENTER,
    val singleHorizontal: Int = -1,
    val singleBottomAlign: Int = DualScreenPresets.ALIGN_CENTER,
    val singleBottomHorizontal: Int = -1,
    val singlePanelPreset: Int = -1,
    val fold: FoldOptions = FoldOptions(),
    val dualScreenPreset: Int = DualScreenPresets.OFF,
    val dsKeepRatio: Boolean = false,
    val dsIntFillW: Boolean = false,
    val dsIntFillH: Boolean = false,
    val dsExtFillW: Boolean = false,
    val dsExtFillH: Boolean = false,
    val dsIntAlign: Int = 2,
    val dsIntHorizontal: Int = 1,
    val dsExtAlign: Int = 1,
    val dsExtHorizontal: Int = 1,

    val dsSameSize: Boolean = true,
    val saveLocation: Int = 0,
    val saveFolder: String = "",
    val cpuLoad: Int = 0,
    val glThreadSleep: Boolean = true,
    val lowResTextures: Boolean = false,
    val zipCaching: Boolean = true,
    val customClockEnable: Boolean = false,
    val customClock: Long = 0L,
    val autoload: Boolean = false,
    val smartEdit: Boolean = true,
) {
    fun withFrameskip(type: Int): DsSettings = copy(frameskipType = type, dynamicRes = dynamicRes && type == 0)
    fun withDynamicRes(on: Boolean): DsSettings = copy(dynamicRes = on, frameskipType = if (on) 0 else frameskipType)

    val pointColorCurve: Boolean
        get() = gl16bit && filter == "None" && !blend

    val displayFilter: String
        get() = if (pointColorCurve) "compact/Point" else filter

    /**
     * Packed config word for the core. Pure: callers supply the runtime
     * values so the model has no platform dependencies.
     */
    fun pack(threadCount: Int, fastForward: Boolean, multiplayerActive: Boolean): Long {
        var v = 0L
        v = v or (frameskipValue.toLong() and 15L)
        v = v or (when (frameskipType) { 0 -> 1L; 1 -> 2L; else -> 0L } shl 5)
        v = v or ((audioLatency.toLong() and 3L) shl 8)
        v = v or ((ffwdSpeed.toLong() and 15L) shl 12)
        v = v or ((threadCount.toLong() and 15L) shl 16)
        v = v or ((autofireSpeed.toLong() and 7L) shl 32)
        v = v or ((micLevel.toLong() and 3L) shl 37)
        v = v or ((slot2Type.toLong() and 15L) shl 43)
        if (soundEnabled)        v = v or 0x80000000L
        if (showFps)             v = v or 0x40000000L
        if (fastForward && !multiplayerActive) v = v or 0x20000000L
        if (threaded3D)          v = v or 0x10000000L
        if (cheatsEnabled)       v = v or 0x8000000L
        if (micEnabled)          v = v or 0x4000000L
        if (backupInSavestates)  v = v or 0x2000000L
        if (ignoreGamecardLimit) v = v or 0x1000000L
        if (gl16bit)             v = v or 0x800000L
        if (pointColorCurve)     v = v or (1L shl 51)
        if (autoTrim)            v = v or 0x1000000000L
        if (fixMainScreen)       v = v or 0x800000000L
        if (rtcSystemTime)       v = v or 0x8000000000L
        if (disableEdgeMarking)  v = v or 0x10000000000L
        if (hires3D)             v = v or 0x20000000000L
        if (luaEnabled)          v = v or 0x40000000000L
        if (frameskipSafe)       v = v or 0x800000000000L
        if (preloadRoms)         v = v or 0x1000000000000L
        if (blend)               v = v or 0x2000000000000L
        if (rawSavFormat)        v = v or 0x4000000000000L
        return v
    }

    fun firmwarePacked(): Int =
        (firmwareLanguage and 0xFF) or ((firmwareColor and 0xFF) shl 8) or
        ((bdayMonth and 0xFF) shl 16) or ((bdayDay and 0xFF) shl 24)

    fun autosaveInterval(multiplayerActive: Boolean): Int =
        if (multiplayerActive) 0 else when (autosaveMode) {
            2 -> 300; 3 -> 900; 4 -> 1800; else -> 0
        }
}
