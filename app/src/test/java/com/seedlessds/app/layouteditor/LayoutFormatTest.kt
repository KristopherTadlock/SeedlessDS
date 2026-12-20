package com.seedlessds.app.layouteditor

import com.google.gson.Gson
import com.google.gson.annotations.SerializedName
import com.seedlessds.app.layouteditor.domain.model.Rect
import com.seedlessds.app.layouteditor.domain.model.layout.LayoutConfiguration
import com.seedlessds.app.layouteditor.domain.model.layout.ScreenFold
import com.seedlessds.app.layouteditor.domain.model.ui.Orientation
import com.seedlessds.app.layouteditor.impl.dtos.layout.InsetsDto
import com.seedlessds.app.layouteditor.impl.dtos.layout.LayoutConfigurationDto
import com.seedlessds.app.layouteditor.impl.dtos.layout.LayoutDisplayDto
import com.seedlessds.app.layouteditor.impl.dtos.layout.LayoutDisplayPairDto
import com.seedlessds.app.layouteditor.impl.dtos.layout.PointDto
import com.seedlessds.app.layouteditor.impl.dtos.layout.PositionedLayoutComponentDto
import com.seedlessds.app.layouteditor.impl.dtos.layout.RectDto
import com.seedlessds.app.layouteditor.impl.dtos.layout.ScreenFoldDto
import com.seedlessds.app.layouteditor.impl.dtos.layout.ScreenLayoutDto
import com.seedlessds.app.layouteditor.impl.dtos.layout.UILayoutDto
import com.seedlessds.app.layouteditor.impl.dtos.layout.UILayoutVariantDto
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Assert.fail
import org.junit.Test
import java.lang.reflect.Modifier
import java.util.UUID

/**
 * Characterization tests for the persisted layout JSON format.
 * Golden strings pin the JSON keys. Limit: these run on the plain JVM
 * without R8, where Gson uses source field names anyway, so a golden
 * alone passes with or without @SerializedName and cannot catch the
 * release-build renaming the pins guard against. The reflection test
 * below is the actual guard: it fails if any DTO field loses its pin
 * (or a new DTO field is added without one, for the classes listed).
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
    fun everyDtoFieldPinsItsJsonName() {
        // Field name -> persisted JSON key, for every Gson DTO reachable
        // from LayoutProfiles.encode/decode. Without @SerializedName, R8
        // renaming would silently change the persisted key in release
        // builds (ScreenFoldDto was exactly that case before this PR).
        val expected: Map<Class<*>, Map<String, String>> = mapOf(
            InsetsDto::class.java to mapOf(
                "left" to "left", "top" to "top", "right" to "right", "bottom" to "bottom"),
            LayoutConfigurationDto::class.java to mapOf(
                "id" to "id", "name" to "name", "type" to "type",
                "orientation" to "orientation", "useCustomOpacity" to "useCustomOpacity",
                "opacity" to "opacity", "layoutVariants" to "layoutVariants",
                "panelMode" to "panelMode"),
            LayoutConfigurationDto.LayoutEntryDto::class.java to mapOf(
                "variant" to "variant", "layout" to "layout"),
            LayoutDisplayDto::class.java to mapOf(
                "id" to "id", "type" to "type", "width" to "width", "height" to "height"),
            LayoutDisplayPairDto::class.java to mapOf(
                "mainScreenDisplay" to "mainScreenDisplay",
                "secondaryScreenDisplay" to "secondaryScreenDisplay"),
            PointDto::class.java to mapOf("x" to "x", "y" to "y"),
            PositionedLayoutComponentDto::class.java to mapOf(
                "rect" to "rect", "component" to "component", "alpha" to "alpha",
                "onTop" to "onTop", "buttonMode" to "buttonMode",
                "screenAspectRatio" to "screenAspectRatio"),
            RectDto::class.java to mapOf(
                "x" to "x", "y" to "y", "width" to "width", "height" to "height"),
            ScreenFoldDto::class.java to mapOf(
                "orientation" to "orientation", "type" to "type", "foldBounds" to "foldBounds"),
            ScreenLayoutDto::class.java to mapOf(
                "backgroundId" to "backgroundId", "backgroundMode" to "backgroundMode",
                "components" to "components"),
            UILayoutDto::class.java to mapOf(
                "mainScreenLayout" to "mainScreenLayoutDto",
                "secondaryScreenLayout" to "secondaryScreenLayoutDto"),
            UILayoutVariantDto::class.java to mapOf(
                "uiSize" to "uiSize", "insets" to "insets", "orientation" to "orientation",
                "folds" to "folds", "displays" to "displays", "foldInterior" to "foldInterior"),
        )
        for ((dto, fields) in expected) {
            val declared = dto.declaredFields
                .filter { !Modifier.isStatic(it.modifiers) && !it.isSynthetic }
            assertEquals(
                "${dto.simpleName}: field set changed; pin new fields and update this map",
                fields.keys, declared.map { it.name }.toSet())
            for (field in declared) {
                val pin = field.getAnnotation(SerializedName::class.java)
                assertTrue(
                    "${dto.simpleName}.${field.name} has no @SerializedName; " +
                        "R8 could rename its persisted JSON key",
                    pin != null)
                assertEquals(
                    "${dto.simpleName}.${field.name} JSON key",
                    fields[field.name], pin!!.value)
            }
        }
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
        assertEquals(UUID(0, 1), layouts[0].id)
        assertNull(layouts[0].name)
        assertEquals(LayoutConfiguration.LayoutType.CUSTOM, layouts[0].type)
        assertEquals(LayoutConfiguration.LayoutOrientation.PORTRAIT, layouts[0].orientation)
        assertTrue(layouts[0].useCustomOpacity)
        assertNull(layouts[0].panelMode)
        assertEquals(80, layouts[0].opacity)
        assertTrue(layouts[0].layoutVariants.isEmpty())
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
        // The other end of the range: a check of only `<= 100` would
        // pass the case above and accept this.
        val negativeOpacity = """[{"id":"00000000-0000-0000-0000-000000000001","type":"CUSTOM","orientation":"PORTRAIT","useCustomOpacity":false,"opacity":-1,"layoutVariants":[]}]"""
        try {
            LayoutProfiles.decode(negativeOpacity)
            fail("opacity < 0 must be rejected")
        } catch (expected: IllegalArgumentException) {
        }
        val missingId = """[{"type":"CUSTOM","orientation":"PORTRAIT","useCustomOpacity":false,"opacity":50,"layoutVariants":[]}]"""
        try {
            LayoutProfiles.decode(missingId)
            fail("missing id must be rejected")
        } catch (expected: IllegalArgumentException) {
        }
    }

    @Test
    fun roundTrip() {
        // Non-null name: with null, encode+decode both dropping the
        // field would still round-trip equal. Null-name decode is
        // covered by decodeLegacyJsonMissingNewerFields.
        val layout = LayoutConfiguration(
            id = UUID(0, 2), name = "Round",
            type = LayoutConfiguration.LayoutType.DEFAULT,
            orientation = LayoutConfiguration.LayoutOrientation.LANDSCAPE,
            useCustomOpacity = true, opacity = 100,
            layoutVariants = emptyMap(), panelMode = "DUAL")
        val back = LayoutProfiles.decode(LayoutProfiles.encode(listOf(layout)))
        assertEquals(listOf(layout), back)
        assertTrue(LayoutProfiles.encode(listOf(layout)).contains(""""panelMode":"DUAL""""))
    }
}
