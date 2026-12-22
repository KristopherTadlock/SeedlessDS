// What ra_frame() and ra_stop() call in the files of this folder.
#pragma once

#include "session.h"

namespace ra {

// layer.cpp
void layer_notice(const Notice &notice);
void layer_stop();

// settings_rows.cpp: builds the rows again when the account changed
void settings_rows_frame();
void settings_rows_stop();

}
