# Settings, states, key map, cheats and help

`../README.md` has the rules for all screens and the reference commit. `screens.h` is for this folder only.

| File | What it has |
| --- | --- |
| `settings.cpp` | the settings, global and of the game; the presets' page |
| `states.cpp` | the ten states with their pictures |
| `keymap_screen.cpp` | the three profiles of the key map, and waiting for a key |
| `cheats_screen.cpp`, `cheat_list.cpp`, `cheats_core.c` | the database's and the user's cheats |
| `info.cpp` | mapping of known controllers, system files, help, licenses |
| `parts.cpp` | symbols, tabs and lists that more than one of them needs |

The settings are a copy. It is written when the screen is left, and before the key map, the mapping or the system files open, as in the app; without a change nothing is written. The game's own file is made with the first change in its scope.

The cheat database can have thousands of cheats for a game. `LongList` asks for the names of the rows that are drawn, and for no others.

`cheats_core.c` puts two things right that the core gets wrong on Android too. It knows the core's structures, so look at it when the core changes:

- `cheats_remove_entry()` moves the switches of the cheats behind the deleted one, but each cheat keeps its pointer to the old place.
- `cheats_list_add_entry()` can move the whole array of switches, and the cheats before keep pointers into the freed one.

## What is different from the app

| Subject | The app | Here | Why |
| --- | --- | --- | --- |
| Rows that are not there | Disable Back button, diagnostic log, cover pictures, other icon, open the last game, external display | hidden, and their values stay in the file | nothing here can do them |
| Rows that do nothing | 16 settings are read by nothing in the app either, for example "Load needs confirmation" and "Sleep on render thread" | shown, with the same values in the file | the files are shared with Android |
| Internal resolution | cannot be changed while a game runs | can be, and counts from the next start | there is no other way to the settings than in a game |
| Place of the saves | at once | from the next start; a folder of the user's own can be kept but not chosen | the core has the paths since the start |
| Sliders in percent | cut off to a whole number | rounded | a step up and a step down gave another value |
| Waiting for a key | a "Cancel" button to touch | gives up after ten seconds too | each button of a pad is an answer |
| Delete a state, clear a key | touch | the pad's upper button or Delete | — |
| A cheat's code | one field with many lines | a row for each line | the plane's keyboard writes one line |
| Install a BIOS, export the data | there | not there; the files are only checked | copy them with the file manager |
| Year of the DS clock | a calendar | 1970 to 2099 | — |

A state is written by a thread of the core. `states.cpp` asks `nds_state_saving()` until it is done, and then looks for the new file; until then it takes no other save.

As in the app: a state is written over and loaded without a question. Slot 10 is called "Quick", though the quick save key uses the ninth. Names in the database are read as UTF-8 only. The core writes the cheats' files in place, not to a temporary file.

## Tests

`tests/screens/` has a program for ctest that uses each screen with keys and touches, in English and Chinese, with an app that is not there, and `run_screens.py`, which uses the installed program with the core's test game and looks at the files and at what the game does.
