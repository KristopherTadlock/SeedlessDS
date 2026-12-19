package com.seedlessds.app.layouteditor.impl.dtos.layout

import com.google.gson.annotations.SerializedName
import com.seedlessds.app.layouteditor.domain.model.layout.ScreenFold
import com.seedlessds.app.layouteditor.utils.enumValueOfIgnoreCase

data class ScreenFoldDto(
    // Explicit names: this was the only DTO relying on field names for
    // its JSON keys, which R8 renaming would silently break.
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