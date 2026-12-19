package com.seedlessds.app.layouteditor

import com.google.gson.Gson
import com.seedlessds.app.layouteditor.domain.model.Rect
import com.seedlessds.app.layouteditor.domain.model.layout.LayoutConfiguration
import com.seedlessds.app.layouteditor.domain.model.layout.ScreenFold
import com.seedlessds.app.layouteditor.domain.model.ui.Orientation
import com.seedlessds.app.layouteditor.impl.dtos.layout.ScreenFoldDto
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Assert.fail
import org.junit.Test
import java.util.UUID

/**
 * Characterization tests for the persisted layout JSON format.
 * Golden strings pin Gson field names — including ScreenFoldDto, whose
 * fields now carry explicit @SerializedName pins (added in this PR); golden below pins the keys.
 */
class LayoutFormatTest {

    @Test
    fun screenFoldDtoGoldenJson() {
        val dto = ScreenFoldDto.fromModel(
            ScreenFold(Orientation.PORTRAIT, ScreenFold.FoldType.GAP, Rect(1, 2, 3, 4)))
        assertEquals(
            """{"orientation":"PORTRAIT","type":"GAP","foldBounds":{"x":1,"y":2,"width":3,"height":4}}""",
            Gson().toJson(dto))
        val back = Gson().fromJson(
            """{"orientation":"PORTRAIT","type":"GAP","foldBounds":{"x":1,"y":2,"width":3,"height":4}}""",
            ScreenFoldDto::class.java).toModel()
        assertEquals(Orientation.PORTRAIT, back.orientation)
        assertEquals(ScreenFold.FoldType.GAP, back.type)
        assertEquals(Rect(1, 2, 3, 4), back.foldBounds)
    }

    @Test
    fun encodeMinimalLayoutGolden() {
        val layout = LayoutConfiguration(
            id = UUID(0, 1), name = "Test",
            type = LayoutConfiguration.LayoutType.CUSTOM,
            orientation = LayoutConfiguration.LayoutOrientation.PORTRAIT,
            useCustomOpacity = false, opacity = 50,
            layoutVariants = emptyMap(), panelMode = null)
        // panelMode null is omitted by default Gson settings.
        assertEquals(
            """[{"id":"00000000-0000-0000-0000-000000000001","name":"Test","type":"CUSTOM","orientation":"PORTRAIT","useCustomOpacity":false,"opacity":50,"layoutVariants":[]}]""",
            LayoutProfiles.encode(listOf(layout)))
    }

    @Test
    fun decodeLegacyJsonMissingNewerFields() {
        val json = """[{"id":"00000000-0000-0000-0000-000000000001","name":null,"type":"custom","orientation":"portrait","useCustomOpacity":true,"opacity":80,"layoutVariants":[]}]"""
        val layouts = LayoutProfiles.decode(json)
        assertEquals(1, layouts.size)
        assertEquals(LayoutConfiguration.LayoutType.CUSTOM, layouts[0].type)
        assertEquals(LayoutConfiguration.LayoutOrientation.PORTRAIT, layouts[0].orientation)
        assertNull(layouts[0].panelMode)
        assertEquals(80, layouts[0].opacity)
    }

    @Test
    fun decodeRejectsDuplicateIdsAndBadOpacity() {
        val dup = """[{"id":"00000000-0000-0000-0000-000000000001","type":"CUSTOM","orientation":"PORTRAIT","useCustomOpacity":false,"opacity":50,"layoutVariants":[]},{"id":"00000000-0000-0000-0000-000000000001","type":"CUSTOM","orientation":"PORTRAIT","useCustomOpacity":false,"opacity":50,"layoutVariants":[]}]"""
        try {
            LayoutProfiles.decode(dup)
            fail("duplicate ids must be rejected")
        } catch (expected: IllegalArgumentException) {
        }
        val badOpacity = """[{"id":"00000000-0000-0000-0000-000000000001","type":"CUSTOM","orientation":"PORTRAIT","useCustomOpacity":false,"opacity":101,"layoutVariants":[]}]"""
        try {
            LayoutProfiles.decode(badOpacity)
            fail("opacity > 100 must be rejected")
        } catch (expected: IllegalArgumentException) {
        }
    }

    @Test
    fun roundTrip() {
        val layout = LayoutConfiguration(
            id = UUID(0, 2), name = null,
            type = LayoutConfiguration.LayoutType.DEFAULT,
            orientation = LayoutConfiguration.LayoutOrientation.LANDSCAPE,
            useCustomOpacity = true, opacity = 100,
            layoutVariants = emptyMap(), panelMode = "DUAL")
        val back = LayoutProfiles.decode(LayoutProfiles.encode(listOf(layout)))
        assertEquals(listOf(layout), back)
        assertTrue(LayoutProfiles.encode(listOf(layout)).contains(""""panelMode":"DUAL""""))
    }
}
