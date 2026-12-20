package com.seedlessds.app.layouteditor.impl.dtos.layout

import com.google.gson.annotations.SerializedName
import com.seedlessds.app.layouteditor.domain.model.layout.ScreenFold
import com.seedlessds.app.layouteditor.utils.enumValueOfIgnoreCase

data class ScreenFoldDto(
    // Explicit names: this was the only DTO relying on field names for
    // its JSON keys, and it was not kept, so R8 could rename the fields
    // in release builds. These pins therefore DO change what release
    // builds write for a non-empty folds list (source names instead of
    // possibly-renamed ones) — that is the intended fix, not a
    // byte-identical no-op outside debug/JVM. Nobody is affected
    // today: no code path constructs a non-empty folds list (the only
    // construction passes emptyList(); non-empty can only arrive by
    // decoding JSON), so no persisted layout carries these keys yet.
    @SerializedName("orientation")
    val orientation: String,
    @SerializedName("type")
    val type: String,
    @SerializedName("foldBounds")
    val foldBounds: RectDto,
) {

    fun toModel(): ScreenFold {
        return ScreenFold(
            enumValueOfIgnoreCase(orientation),
            enumValueOfIgnoreCase(type),
            foldBounds.toModel(),
        )
    }

    companion object {
        fun fromModel(fold: ScreenFold): ScreenFoldDto {
            return ScreenFoldDto(
                fold.orientation.name,
                fold.type.name,
                RectDto.fromModel(fold.foldBounds),
            )
        }
    }
}