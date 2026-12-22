# The screens of the Linux program

The reference is the Android app at commit `3bd4645d1a5c9dacb2a485eadbb1089de44a0c73` (version 1.0.1, versionCode 111): `GameMenu`, `SettingsScreen` and so on in `app/src/main/java/com/seedlessds/app/emu`. The texts in `linux/res/v101` are that commit's `strings.xml` files without a change, because newer ones say things that this version does not do.

## Who has which files

Everything below the first row can be written at the same time. A part changes only its own files; if the foundation lacks something, change the foundation in a commit of its own.

| Part | Files | Has to give |
| --- | --- | --- |
| Foundation | `CMakeLists.txt`, `src/` but `layout.c`, `ui/*`, `ui/model/`, `tools/`, `res/`, `third_party/`, `tests/ui/`, `tests/units.c`, `tests/run_game.py`, `.github/workflows/linux.yml` | what is in `ui/ui.h`, `ui/screen.h`, `ui/widgets.h`, `src/app_api.h` |
| Screens | `ui/screens/`, `tests/screens/`, `tests/installed.d/screens.txt` | `make_settings_screen()`, `make_state_screen()`, `make_cheats_screen()`, `make_help_screen()` of `ui/parts.h` |
| Play | `play/`, `src/layout.c`, `tests/play/`, `tests/layout.c`, `tests/layout_test.py`, `tests/installed.d/play.txt` | `src/play.h`, `play_layer` of `src/layer.h`, `make_presets_screen()`, `make_edit_controls_screen()` |
| RetroAchievements | `ra/`, `tests/ra/`, `tests/installed.d/ra.txt` | `src/ra.h`, `ra_layer`, `make_achievements_screen()`, `make_leaderboards_screen()`, `ra_settings_rows()` |

Each part has a `sources.cmake` with its sources and libraries. Its stubs (`stubs.c`, `stubs.cpp`, `screens_stub.cpp`) build and do nothing; replace them one by one. The program links the parts as OBJECT libraries, so a function that two files define is an error of the linker.

Tests of a part:

- `tests/PART/CMakeLists.txt` is read if it is there. Use `seedless_target()` for each executable and `add_test()`. For a screen, link `seedless_ui seedless_parts seedless_fake_app` and the part's own objects (`seedless_screens`, `seedless_play` or `seedless_ra`), and use `tests/ui/harness.h`: it presses keys, touches and reads the drawn texts without a display. The fake's versions of `parts.h`, `play.h` and `ra.h` are weak, so the real ones take their place. `check.h` has `CHECK` and `CHECK_EQUAL`.
- `tests/PART/ci.sh PROGRAM ROM BUILD OUTPUT` runs after `run_game.py`, with the program installed. Pictures and logs in `OUTPUT` are kept.
- `tests/installed.d/PART.txt` names every file that the part installs, one a line, as `./usr/share/...`. CI fails for a file that is missing or that nothing names.

## How it works

`src/main.c` has the loop. The Back and Escape keys and the pad's Guide button call `ui_open()`. The first screen that opens pauses the core, lets go of everything that is held and takes the pads and keyboards (`app_screens_opened()`); the last one that closes gives them back. A key that is held at that moment does nothing in the game until it is pressed again. While a screen is open the core's last picture stays under it, and the display is drawn only after an event, a repeat of a held direction, or when `next_ms()` of the screen or of a layer says so.

`ui.cpp` keeps a stack of `Screen` objects and draws the upper one, or for dialogs also the one below. Dear ImGui is there for its fonts, its list of shapes and its OpenGL ES 2 renderer only. It has no windows and gets no input: a pad moves one cursor, as in the app. ImGui's context, the textures and the mapped font files are there only while something is visible, and go with the first frame after the menu. While nothing is visible `ui_frame()` asks two functions and returns.

`play_layer` and `ra_layer` are drawn in the same ImGui frame, with the same functions as a screen. The touch controls are under an open screen and not drawn, unless its `see_through()` is true ("Edit controls" draws its own); RetroAchievements' pop-ups are over everything. The whole frame is turned by `play_turn()` after it is drawn, and touches are turned back, so nothing else has to know about it. `ui_event()` gets an event first, then the layers, then the game.

Rules:

- Sizes are in dp and sp as in the Kotlin source; `dp()` makes pixels. The shorter side of the display is at least 360 dp.
- Text comes from `tr()`, `trf()` and `trn()` with the names of `strings.xml`. Do not write text into the code. If Linux needs a text that the app does not have, put it in a file of its own next to `res/v101`, not into the copies.
- A screen changes settings with a copy and `app_save_settings()`. A slider that is held calls it for each step, and each call writes a file and waits for the card: change what is shown at once, and save when the key is let go of (`key()` with `down` false) or in the destructor.
- Free textures in the destructor. A closed screen is deleted after the frame that it was drawn in.
- A callback of a row may build all rows again and open or close screens.
- Every screen has to work with the D-pad and two buttons.
- Nothing of a token or password goes into the log. `write_file()` takes the mode: 0600 for the token.
- Libraries that are built here need `-ffixed-x18` and have to be STATIC or OBJECT (Buildroot sets `BUILD_SHARED_LIBS`), and nothing may be downloaded while CMake runs.

`ui/model/` has no screens in it and is tested on its own: `PrefsFile` (Android's XML files), `settings.h`, `KeyMap`, `ControlLayout`, `Profiles`, `MenuCursor`.

`tools/font_instance.py` makes the three fonts from the app's variable ones when the program is built, because `stb_truetype` only knows a font's default weight, which is the thinnest. `tools/strings_gen.py` makes the string table. Both need only Python's standard library.

## What is different from the app

| Subject | The app | Here | Why |
| --- | --- | --- | --- |
| Columns of the game menu | 3 on a display that is wider than high, else 1 | 3 from 560 dp on, 2 below that, 1 on an upright or square display | a 4:3 display is 480 dp wide, where names would be cut |
| "Change layout" | not there with a dual screen preset and a second display | there unless one screen is shown alone | a preset only sets the layout here, as in the app without a second display |
| "Show controls" | always there | only with a touch screen | without one there is nothing to show |
| `_DisableBackButton` | Back does nothing | kept in the file, but Back and Escape open the menu | often it is the only way in: do not show this switch |
| Back, Escape and Guide | Back opens the menu, a bound key too | they open it only while they have no DS key or function | the key map goes first |
| Guide in the menu | — | closes the menu | the key that opened it |
| Left stick in menus | a step for each axis | a step for the axis that is further out | a stick that is not held straight moved in two directions |
| Pictures in the menu | the cover of the game list | the game's own icon, or the first letter of its name for an archive or a game without one | there is no game list |
| Icons | Material Symbols | shapes drawn after them | no other font is needed |
| Animations, a list that keeps moving after a drag | there | not there | nothing is drawn while nothing happens |
| Dialogs | the first button is not marked before a key is pressed | "Cancel" is selected | a pad has no pointer |
| Entering a text | Android's keyboard | the keyboard of Thimsy's Dual Screen plane, else a dialog for a real keyboard | — |
| A saved password | shown as dots | the field starts empty | it is not handed to another program |
| "Edit controls" | for touch only | with buttons too: L and R choose, the D-pad moves, X and Y change the size, Select hides; without a touch screen it has the two screens only | a pad has no pointer |
| Reset in "Edit controls" | at once | asks first | a button is pressed by mistake more easily; it empties the file at once |
| Dragging a control that is not at 1x | it is slower or faster than the finger | it follows the finger | the app divides by the size twice |
| The size of a screen above 1x | the slider goes back to 1x | it can keep and lower the size it has | Thimsy's layouts have larger ones |
| The dual screen presets | also how a screen fills its panel | only the preset and "Integer scale" | the others act with a second display only; their values stay |
| Rotation (`_RotationMode`, the vertical layout) | Android turns the display | the picture, the touches and the menu are turned in the window; a square one only upside down; not on a monitor (`THIMSY_OUTPUT`) | the window cannot be turned |
| Vibration of the touch controls | the device's | only with a motor of the device that SDL finds as a "vibrator" | that of a pad belongs to the game |
| Hidden settings | — | every setting keeps its value in the file | the files are shared with Android |
| Order in the XML files | that of a hash map | the order of the file, new names last | Android reads any order; a file that is not changed stays the same bytes |
| Order of profile names | Java's `compareTo` without case | the same for ASCII, by bytes for other letters | — |
| A change of `_Hires3D` or `_GlUse16Bit` | at once | when the screen closes | the picture under it would be drawn in the wrong format |
| Text sizes | the system's font size | fixed | — |
| The token of RetroAchievements | in Android's encrypted preferences | `ra_token`, two lines, mode 0600 | there is no store for secrets; the settings leave out "encrypted" |
| No answer from RetroAchievements at the start | nothing until the next start | asked again after 15, 30, 60 and then every 120 seconds | the network of a handheld often comes later than the game |
| Progress of an achievement | never drawn: `raAchievementList` gives a hundred times the percent | drawn | a mistake of the app; the shared code gives what it gave |
| Progress beside a save state | `onSaveState` deletes the file that it has just written | it stays, and goes with the state | a mistake of the app |
| Sound of an unlock | a player of its own | mixed into the game's sound | a second sound device cannot be opened everywhere |

## RetroAchievements

`app/src/main/cpp/ra_core.c` is rcheevos' client for both programs, always in Casual (softcore) mode, which is all that 1.0.1 has. `ra_client.c` is its JNI side and `ra/session.cpp` its Linux side; CI builds the app's library before and after the split and compares what both do in one session.

The client belongs to a thread of its own, libcurl to another one, and files are read and written by a third. The threads start only when RetroAchievements is on, or when the settings show the account. For each frame `ra_frame()` counts and wakes the client, which looks at the game's memory a moment later, as in the app; frames while a screen is open do not count. Around a state or a reset three frames are left out, because the core does them at the end of a frame. An unlock without a server is kept until the program ends and sent when the server is back.

`ra_stop()` waits up to 0.3 seconds for an unlock that is on its way and gives up everything else at once. Pictures are kept in `cache/ra`, at most 1500. `ra_host_override.xml` names a server on 127.0.0.1 for the tests, as in the app; no other plain HTTP is spoken.

Not there, as in 1.0.1: a game in an archive is not identified. Newer versions of the app do that with `ra_rom_hash.c` and `nds_load_rom_observed()`, which would work here too.

What no device has shown yet: this has run on GitHub's ARM machines with Mesa's software OpenGL and a virtual display. Real panels, pads, touch screens, the plane's keyboard and the menu's look and speed on them are untested.
