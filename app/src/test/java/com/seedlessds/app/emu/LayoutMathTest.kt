package com.seedlessds.app.emu

import com.seedlessds.app.layouteditor.domain.model.Rect
import org.junit.Assert.assertEquals
import org.junit.Test

/** Characterization tests for pure layout math. */
class LayoutMathTest {

    private fun fit(keep: Boolean, integer: Boolean, align: Int = 1, horiz: Int = 1) =
        LayoutSlotFit(keep, integer, fillWidth = false, fillHeight = false,
            align = align, horizontal = horiz)

    @Test
    fun slotFitKeepRatio() {
        assertEquals(Rect(100, 0, 800, 600), fit(keep = true, integer = false).fit(Rect(0, 0, 1000, 600)))
    }

    @Test
    fun slotFitInteger() {
        assertEquals(Rect(116, 12, 768, 576), fit(keep = true, integer = true).fit(Rect(0, 0, 1000, 600)))
    }

    @Test
    fun slotFitNoKeepReturnsSlot() {
        assertEquals(Rect(0, 0, 1000, 600), fit(keep = false, integer = false).fit(Rect(0, 0, 1000, 600)))
    }

    @Test
    fun slotFitDegenerateSlotUnchanged() {
        assertEquals(Rect(5, 5, 0, 600), fit(keep = true, integer = false).fit(Rect(5, 5, 0, 600)))
        assertEquals(Rect(5, 5, 1000, -1), fit(keep = true, integer = true).fit(Rect(5, 5, 1000, -1)))
    }

    @Test
    fun slotFitAlignmentAnchors() {
        val slot = Rect(0, 0, 800, 700)
        assertEquals(0, fit(true, false, align = DualScreenPresets.ALIGN_TOP).fit(slot).y)
        assertEquals(700 - 600, fit(true, false, align = DualScreenPresets.ALIGN_BOTTOM).fit(slot).y)
        assertEquals(0, fit(true, false, horiz = 0).fit(Rect(0, 0, 1000, 600)).x)
        assertEquals(200, fit(true, false, horiz = 2).fit(Rect(0, 0, 1000, 600)).x)
    }
}
