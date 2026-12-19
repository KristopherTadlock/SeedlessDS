# SeedlessDS Linux port — design document

Status: decided 2026-12-19 (see §11 decisions log); reviewed three times
before implementation. This document is the first commit of branch
`refactor/shared-architecture`, based on upstream `main` @ `437c7f8b`
(versionName 1.0.4). Core submodule: SapphireRhodonite/SeedlessDS-Core,
branch `mainSub` @ `e5cd9c13` (surveyed separately; the app clone's
`core/` submodule was not initialised).

**No hardware floor (decision D1).** There is no minimum-spec handheld
below which SeedlessDS-on-Linux refuses to run or is not designed for.
The design scales down as far as reasonably possible across Linux
handhelds: capability is detected at runtime, resource budgets are
measurement targets rather than exclusion gates, and features degrade
gracefully (smaller caches, lower default internal resolution, reduced
UI effects, alternative shell) instead of the application being absent.
RG35XX-class hardware (1 GB RAM, Cortex-A53) — upstream's stated Linux
target class — is a useful low-end *measurement reference*, not a floor:
devices below it get a degraded-but-working experience where the core
itself can run, and devices above it get the full experience. The only
hard limits are those imposed by the core/emulation itself (a device
that cannot run the DS core at usable speed on Android-class settings
will not magically do so on Linux), and those are reported honestly
per-device rather than encoded as an artificial cutoff.

## 0. Existing Linux work — investigated first

**Finding: there is no committed Linux frontend work to extend, in either
repository. There is, however, substantial committed *portability* work in
the core, and the design below builds on that rather than redoing it.**

Evidence (2026-12-19 survey; clones tripped an execution-risk check, so this
is plain file reading + public web, no builds):

- Frontend repo (SeedlessDS @ `437c7f8b`, 47 commits):
  the only Linux mention in code/docs is the README roadmap line: "A Linux
  frontend remains a future direction; there is no released Linux
  application in this repository." No `commonMain`, no expect/actual, no
  SDL/KMS/Wayland/desktop code, no Linux branch visible in public signals,
  no CI workflows (`.github/` holds only issue templates + images), no
  tests (`app/src` has only `main`). Press coverage consistently describes
  Linux as planned/roadmap (targeting RG35XX SP-class handhelds), never as
  in-tree work. One secondary source says "already in the works"; nothing
  in either repo corroborates committed code, so treat that as roadmap
  intent, possibly private/uncommitted work we cannot see.
- Core repo (SeedlessDS-Core @ `e5cd9c13`): no Linux platform directory and
  no Linux build path — `src/CMakeLists.txt` unconditionally includes
  `platform/android/CMakeLists.txt`, and the app CMake links `log`,
  `OpenSLES`, `GLESv2`, `EGL`, `android`. **But** the core is already
  structured for porting:
  - Public C API: `include/seedlessds/nds.h` (196 lines: lifecycle, ROM
    loading, config, frame execution, input, screen buffers, save states,
    cheats, memory) plus `control.h`, `multiplayer.h`, `script.h`,
    `wifi.h`, `cpu_backend.h`.
  - Platform seam is declared, only partly wired:
    `include/seedlessds/platform.h` defines `nds_platform_t` callback
    tables for files, threads, time, audio (incl. mic), memory (exec
    alloc/protect, reserve/alias/unmap — the JIT), video present, and
    log — but `platform_default` populates only files/threads/time;
    audio/memory/video/log callbacks are NULL with no callers. Audio is
    a global OpenSL-shaped `platform_audio_state` poked directly by
    frontend/core code, and JIT mirroring uses `ASharedMemory_create`/
    ashmem directly. Declared ≠ implemented; §4 scopes accordingly.
    `blob_symbols.h` additionally binds 133 symbols (incl. direct GL
    entry points and pthread/clock shims) — that whole surface is part
    of the Linux port, not just the leaks listed below.
  - `src/platform/` splits generic (`files.c`, `threads.c`, `time.c`,
    `platform.c`, `libc_shims.c`) from `src/platform/android/`
    (`audio.c`, `crash.c`, `files.c`, JNI onload/unload), and there is
    already a `src/platform/posix/files_posix.c` (SEEDLESS_ROOT-based path
    resolution) that nothing in the Android build lists — a seed, but it
    implements the JNI-shaped `files_jni_*` ABI, not
    `nds_platform_files_t`; §4 chooses which ABI Linux uses.
  - Conditional Android code exists in places (`#if defined(__ANDROID__)`
    in archive logging, `if(ANDROID)` in wifi CMake), but other places
    include `platform/android/audio.h` unconditionally
    (`src/core/nds.c`, `src/frontend/audio_out.c`, `mic.c`,
    `src/memory/mirror.c` references `libandroid.so`), and
    `blob_symbols.h` binds `__android_log_print`. So the seam is real but
    leaky; closing the leaks is core-side PR work, not a rewrite.
  - Core is C + AArch64 assembly, built from source, GPL-3.0-or-later for
    original/authorized code (see §2 licensing). Unlike a private-core
    situation, **full parity is not blocked by core availability**: the
    same core can build for Linux aarch64 once a `platform/linux` exists.
- WatermelonDS (sibling, melonDS fork, GPL-3.0): relevant for cross-play
  multiplayer protocol and shared UI lineage (layout editor code in
  SeedlessDS visibly descends from the melonDS-Android family), but it is
  also Android-only; no Linux work there to inherit. Not surveyed in depth;
  decision D10 keeps the two frontends' shared-code story aligned.

Relation of this proposal to existing work: **extend, don't replace.** The
two-PR plan (§9) takes upstream's stated direction (Linux frontend for
low-end handhelds) and their existing seams (core C API + platform
callbacks + posix files) as the foundation. Nothing upstream has committed
needs discarding; the main risk is duplicating *uncommitted* private work,
which only upstream contact could rule out — and no contact happens until
the owner says so (decision D8).

## 1. Goals / non-goals

Goals (owner's constraints, 2026-12-19):
- Shared architecture: common UI, build imports, and file structure;
  platform details behind seams.
- Android build functionally unchanged (behaviour, application IDs
  `com.seedlessds.app` / `.playstore` / `.debug`, settings/data formats).
- Linux build: all features, same UX as Android, qualified by the
  §3 rating column (same / degraded / exception / absent-on-Android)
  and §5.2's reduced chrome in the lowest capability band.
- Handheld-first: Linux handhelds like Anbernic (KMS/DRM, gamepad-first,
  aarch64, single- and dual-panel), desktop later. No hardware floor
  (D1): scale down as far as reasonably possible; budgets are targets,
  degradation is graceful, nothing is excluded by a spec cutoff.
- Structured for eventual upstream acceptance: two PRs — PR 1 refactor of
  the Android build to ease sharing (zero Linux code, stands alone),
  PR 2 the Linux port stacked on PR 1. No upstream contact until the
  owner asks.

Non-goals:
- No thimsy-os-specific hacks in either PR (thimsy integration is a later,
  separate step; today thimsy ships SeedlessDS 1.0.1 on Android and uses
  DraStic's Linux build as its Linux DS default — context only).
- No core accuracy/feature work, no DSi/Wi-Fi feature work beyond what
  Android already exposes, no desktop packaging in PR 2.
- No change to save-state/save formats, cheat database, or multiplayer
  wire protocol (cross-play with WatermelonDS must keep working).

## 2. Current state (surveyed)

Frontend (`:app`, single Gradle module, `settings.gradle.kts` includes only
`:app`):
- Kotlin (Compose compiler 2.4.21), Jetpack Compose + Material 3 + Android
  Views, Gradle 9.7.0 / AGP 9.3.1, JDK 25 daemon, bytecode Java 17,
  compileSdk 36, minSdk 21 (24 for Play), arm64-v8a only.
- 206 Kotlin files, ~34k lines; 155 files import `android.*`, 51 do not
  — but the 51 are not pure commonMain Kotlin (Gson, `org.json`,
  `java.*` imports); 63 files use `R.string`, 33 `LocalContext`, 84
  Compose. Extraction is semantic work on the largest files, not
  mechanical moves (§4 inventory, §9 spikes).
  Largest: `emu/EmulatorScreen.kt` (1572), `emu/SettingsScreen.kt` (1342),
  `emu/LibraryScreen.kt` (1316), `emu/DsGlView.kt` (1169),
  `layouteditor/ui/LayoutEditorManagerView.kt` (1021, Android Views —
  the hardest UI to share), `layouteditor/` (domain/impl/ui — the most
  already-layered part of the codebase), `emu/MultiplayerLobby.kt` (883),
  `emu/EmulatorActivity.kt` (836), `emu/AchievementsScreen.kt` (788),
  `emu/DsSettings.kt` (660), `emu/ExternalThread.kt` (654).
- Dependencies are declared inline in `app/build.gradle.kts` (no version
  catalog): AndroidX core/appcompat/window/documentfile, Material,
  Compose BOM 2024.12.01, Gson, activity/lifecycle-compose, OkHttp,
  Coil, security-crypto. `datastore-preferences:1.1.1` is declared but
  has zero usages — dead dependency; PR 1a decides explicitly (removal
  as its own commit with APK diff explained, or retention noted dead),
  and audits every dependency the same way before cataloguing.
- Settings/data: SharedPreferences XML throughout — `seedless_config`,
  `keymap`, per-game `pg<profile-suffix>_<gameKey.hashCode()>`, profiles
  via suffixes, plus `rom_library`, `ctrl_layout`, `cartridge_index`,
  `layout_profiles`, `layout_backgrounds`(+`_names`),
  `seedless_multiplayer`, `ra_settings`, `ra_host_override`,
  `rom_platforms`, `runtime_<id>`, and EncryptedSharedPreferences
  `ra_creds` (security-crypto) — plus Gson JSON (layout profiles;
  field names are R8-sensitive), files for saves/states/cheats/box-art
  cache. SAF/documentfile for user-picked folders. Profile/per-game
  derivation via `String.hashCode()` is part of the format contract.
- Native: `app/src/main/cpp/CMakeLists.txt` builds `rcheevos` (submodule,
  pinned v12.3.0), `libseedless_bridge.so` (helpers + RA client),
  `librecon_fn.so` (the core, from `core/` submodule, PGO profile for
  Android arm64 clang14), `librecon.so` (JNI: `recon_android.c` +
  `jni/core_*.c`). Display EGL/GLES, audio OpenSL ES.
  PGO profile applies only under an exact clang-version gate
  (`CMAKE_C_COMPILER_VERSION` 14.0.7 + arm64 + Release + profile
  present); whether `-fprofile-use` fires in the baseline build is
  recorded from the baseline build log before any change (§6), since
  silent perf change is a regression class for this emulator.
- No unit/instrumented tests, no CI. No CONTRIBUTING, no docs/ directory.
  Commit history is short (47 commits) and release-driven.

Core (`core/` submodule → SeedlessDS-Core `mainSub`):
- C + AArch64 assembly (JIT in `src/cpu/jit-arm64/`), modules: cart, core,
  cpu, debug, frontend (archive/cheats/script Lua/shaders/video/audio/
  input/mic), gpu (2d/3d/raster), memory, platform, spi, spu, util, wifi
  (melonDS-derived Wi-Fi/LAN + ENet). Third-party: Lua 5.3, libarchive,
  unarr, LZMA SDK (pinned, hash-verified fetch), rcheevos in the app.
- Public C API + platform callbacks as §0. Android coupling concentrated
  in `src/platform/android/`, the unconditional CMake include, a handful
  of unconditional `platform/android/audio.h` includes, `libandroid.so`
  reference in `memory/mirror.c`, `__android_log_print` symbol binding,
  OpenSL ES mic/audio, crash reporter writing to `/sdcard/Android/data/`.

Licensing (critical, investigated):
- Frontend and core: "Original or authorized project code" GPL-3.0-or-later
  (`LICENSE`, `LICENSING.md` in both repos). DraStic-derived code retains
  attribution to DraStic's authors incl. Exophase; SeedlessCoreDS is a
  reconstruction of DraStic r2.6.0.4a, not an official DraStic release.
  `LICENSING.md` is carefully scoped to original/authorized code; the
  combined core must not be described as GPL-licensed by DraStic's
  authors. **Implication:** contributions keep attribution and terms
  exactly, add no new provenance ambiguity and no new DraStic-derived
  code, and assume no redistribution rights beyond what upstream
  asserts. Distribution of a combined Linux binary is the maintainer's
  call, full stop (§7 distribution).
- Third-party: cheat catalog AGPL-3.0, melonDS-derived game DB + Wi-Fi
  GPL-3.0-or-later, ENet MIT, rcheevos MIT, shaders GPL-2.0-or-later /
  BSD / public domain, replacement BIOS BSD-2-Clause, fonts OFL-1.1.
  All already attributed in-app (Help licenses screen) — Linux must ship
  the same notices.

## 3. Feature / parity matrix

| Feature | Android today | Linux handheld plan |
|---|---|---|
| Library (folders, search, favorites, filters, continue, box art) | Compose + SAF + Coil/OkHttp | Same UI; folders = plain paths; box art same index/cache |
| Single/dual-screen layouts, presets, layout editor | Compose + EGL dual-panel, ExternalThread | Same domain/editor; KMS connectors per panel, SDL2/EGL presentation |
| Emulation (states+screenshots, quick save/load, cheats, per-game settings/profiles, filters, integer scaling, 1x–8x internal res) | Core via JNI | Same core via C API; identical state/save formats |
| Input mapping, hotkeys, turbo, mic, screen swap, layout cycle | KeyMap SharedPrefs, Android key events | evdev/gamepad seam; mappings carry over, bindings per-platform |
| On-screen controls (editable) | Compose overlay | Same editor/rendering; touch where panel supports it |
| RetroAchievements (rcheevos) | Bridge .so + OkHttp | Same rcheevos; HTTP via platform seam |
| Local multiplayer + WatermelonDS cross-play | ENet + melonDS Wi-Fi/LAN, lobby UI | Same protocol/transport; discovery seam (no Wi-Fi Direct) |
| Archives ZIP/7z/RAR | libarchive/unarr in core | Identical (core-side) |
| Frontend launch (`LaunchGame` intent) | Activity alias | CLI equivalent: `seedlessds <rom> [--load-slot N]` |
| Updater / Play / Obtainium | Store channels | Notify-only or none (D6) |
| Crash reporting | Core crash_report to /sdcard | Same report, Linux path |

Parity exceptions: decision D6 (§11). The full matrix lives here, not
in a later PR body, because the issue (§9) gates PR 1b on it. Rating:
same / degraded / exception / absent-on-Android. Every row carries a
verification method (unit / golden / device / manual) in the PR 2
checklist derived from this table; a parity walk after implementation
only discovers drops, so rows are scoped before code.

Additional rows (verified in tree at `437c7f8b`):
- **Phantom** (two-instance local play, separate processes/panels,
  save isolation): scoped before the issue — Linux model is two
  supervised processes (launcher §7) or explicit D6 exception; not
  deferred past shell design.
- **External info panel** (library/settings/lobby context on second
  panel): distinct content contract per screen, mapped explicitly.
- **Multiplayer sub-modes**: ROM play (≤8), Download Play guest,
  PictoChat (≤16, real-BIOS gated), invite codes, host diagnostics.
  Wi-Fi Direct is group formation (generated SSID/password), not mere
  discovery: LAN replacement changes join semantics (same-AP), and
  Linux↔WatermelonDS-Android cross-play in both directions, interface
  binding, broadcast/multicast, AP isolation are tested, not assumed.
- **RetroAchievements depth**: leaderboards, encore, unofficial,
  spectator, rich presence, popups/sound, offline queue, badges,
  per-slot `.ra` sidecars, token storage. Hardcore mode is
  **absent-on-Android** (hardcoded off; only score display) — not
  added on Linux, not a parity target.
- **System tools**: real-BIOS install (validated), firmware settings,
  firmware boot, Slot-2 accessory, RTC/custom clock, data export
  (export-only on Android; no import — D5 migration asymmetry noted).
- **Save-location modes**: next-to-ROM / app storage / custom /
  frontend-parent / per-profile, migrate-on-access — mapped to Linux
  paths explicitly; CLI contract depends on them.
- **States**: 11 slots incl. pause-autosave, thumbnails, confirmations,
  autosave/autoload, backup-in-states, RA sidecars.
- **Cheats + Lua**: custom cheat CRUD, bundled DB, scripting toggle —
  untrusted ROM/Lua/archive parsing is a security surface (§10).
- **Input depth**: 3 keymap profiles, analog modes/deadzone/triggers/
  analog-touch, rumble-device selection, extra functions, 9 special
  actions, stylus. Gyro/battery/lid/volume are absent-or-dead on
  Android — new-or-absent, not parity seams.
- **Two editors**: on-screen-controls editor (shared) vs layout editor
  (6,769 lines, UI is Android Views — Linux is a Compose rewrite, the
  largest single parity cost, priced in §9 spike).
- **Library/settings depth**: virtual folders, sorting, RA/DSiWare
  filters, cartridge index, play-time, shortcuts, per-game slots;
  10 settings categories (~114 rows) with per-setting Linux defaults
  mapped (thread count, internal res, zip caching, preload, filters).
- **DSi/in-game Wi-Fi**: what Android actually exposes (`.dsi` filter/
  box art) vs core capability stated from code before §1's non-goal
  means anything.
- **Launch contract**: `rom_uri`/`rom_path`/`load_slot`/`firmware_boot`,
  filename-only unique match, VIEW extensions, already-running
  behaviour, exit codes — CLI mirrors all of it.
- **Crash reporting**: signal-handler `-crash.zip` contents/privacy,
  JVM handler conflicts, placement.
- **Control protocol** (`ReleaseCommandReceiver`, `RuntimeControl`,
  RA host-override receiver): security decision — exception or
  authenticated Linux equivalent, never blind replication.
- **Updater**: none in-app on Android (external channels); Linux
  notify-only would be new feature, rated as such. No Play services
  in tree; that exception is empty.
- **Accessibility/locales**: en + zh (partial → fallback), per-app
  locale has no Linux equivalent (`LANG` or in-app picker = new UX),
  DayNight, gamepad hints.

## 4. Proposed shared architecture

Two layers, because the codebase already has two layers:

**Core (C): extend the existing seam.** Add `src/platform/linux/`
(audio via ALSA/SDL, files via existing posix implementation, crash path,
log) beside `src/platform/android/`; make `src/CMakeLists.txt` select the
platform directory by target instead of unconditionally including Android;
close the leaky includes (`platform/android/audio.h` → platform audio
interface — a semantic refactor of the audio path, since audio state is
a global struct today, needing its own Android regression check;
`libandroid.so`/ashmem mirroring → implemented platform memory callbacks
(declared in `nds_platform_memory_t` but currently NULL/uncalled);
`__android_log_print` → log callback; blob-symbol surface audited).
Linux file access uses the `nds_platform_files_t` ABI, with
`files_posix.c`'s path-resolution logic adapted into it rather than
keeping the JNI-shaped ABI. Core changes are the smallest, most
upstreamable part and are
are PR 2; core PR 1 is neutral moves only (§9, decision D3 as refined
in review round 2).

**Frontend (Kotlin): Kotlin Multiplatform `:shared` + thin shells.**
- `:shared` (commonMain): library/settings/layout domain, cheat/state/
  profile logic, RA client logic, multiplayer lobby logic, and the
  Compose UI screens, with expect/actual seams for: file access/folders,
  preferences storage, HTTP, image loading, input events (incl. hotplug,
  keyboard-mapped built-in controls, mapping DB, analog calibration),
  display/panel enumeration, audio routing/focus, lifecycle, paths,
  text input/IME (gamepad-first entry for search/cheats/lobby), rumble,
  gyro/accel (iio), lid/power/volume keys, battery, suspend/resume,
  mic absence, network discovery, timezone/clock, locale/fonts (CJK
  fallback), file picking, notifications. Each seam is marked
  implement / degrade / parity-exception in the PR 2 matrix.
- `:app` stays the Android application (same IDs, manifest, signing,
  JNI in `app/src/main/cpp`), depending on `:shared` androidMain actuals.
- `:linuxApp` (PR 2): handheld shell — SDL2 platform seam (§7), EGL
  game surface, plain-path storage — hosting the same Compose UI and
  calling the core C API (JNI on JVM; cinterop in the Kotlin/Native
  low-band shell, §5.2).
- Version catalog (`gradle/libs.versions.toml`) for common build imports;
  package names unchanged (`com.seedlessds.*`).
- Source-set split, decided by the native-shell question (§5.2): logic
  that a Kotlin/Native shell must reuse (settings model, layout domain,
  cheat/state/profile logic, RA/lobby logic) goes in pure `commonMain`
  — no `java.*`, Gson, OkHttp, or `org.json`; those move behind seams
  (serialization, HTTP) with per-platform actuals. UI screens shared
  between Android and the Linux JVM shell may live in a `jvmShared`
  intermediate source set where that is materially cheaper, provided
  the Android Compose BOM vs Compose Multiplatform version pairing is
  pinned and screens compile against the common API subset (spike in
  §9 proves one real screen, Library, before extraction commits).
  A per-file inventory (commonMain / jvmShared / androidMain, blocking
  imports named) is PR 1's second commit, before any moves.

The honest uncertainty is the Linux UI runtime across the handheld
spectrum (§5). With no hardware floor, this is not a pass/fail gate on
one reference device: PR 2 starts with a measured scaling prototype —
the same shell measured at several capability points (memory-constrained
runs, low-end reference hardware, stronger handhelds) — and the result
decides *where each shell is the default*, not whether low-end devices
are supported. The architecture above is chosen so PR 1 (extraction +
seams) is correct under either runtime outcome.

## 5. Alternatives considered

1. **KMP + Compose Multiplatform on JVM (recommended, scaling-measured).**
   Central risk, stated plainly: Compose Multiplatform on JVM is an
   AWT-window toolkit (Skiko); there is no supported API to render a
   Compose scene into our own KMS/EGL surface. Options: (i) require a
   Wayland/X11 session — excludes KMS-only handheld images, contrary to
   D1's spirit; (ii) experimental `ComposeScene` into our own Skia
   surface — unsupported API, we own input dispatch, focus, text input,
   frame clock, density, and Skia/game GL-context sharing; (iii) SDL2
   window/surface as Compose host. A throwaway spike of (ii)/(iii),
   verifying aarch64 Skiko artifacts and glibc baseline, is the first
   PR 2 step and a precondition for PR 1's extraction shape (§9) —
   it can fail, and §5.2 is the consequence, not an afterthought.
   Common UI literally shared; same UX by construction. Risk: JVM + Skia
   footprint and startup at the low end of the spectrum (RG35XX-class
   reference: 1 GB RAM, Cortex-A53; weaker devices exist and are not
   excluded), aarch64 Linux Compose/Skiko support maturity, and carrying
   a JRE in a handheld image. Mitigation: scaling prototype in PR 2
   measuring cold start, RSS, and frame pacing across capability points
   (cgroup/QEMU memory limits, low-end reference, stronger handhelds),
   adaptive JVM heap sizing, trimmed JRE, and the degradation ladder in
   §7. Game surface stays native EGL either way, so emulation memory is
   not competing with a second renderer.
2. **KMP shared logic + native SDL2 shell UI.** Lightest runtime, best
   KMS fit, but UI is rewritten — violates common-UI/same-UX unless the
   shell re-implements every screen faithfully, doubling maintenance.
   Under no-floor (D1) this is not merely a failure fallback: if scaling
   measurements show a capability band where the JVM shell is not viable
   but the core is, the native shell is how those devices still get
   SeedlessDS. It is Kotlin/Native + SDL2 cinterop over `:shared`
   commonMain logic (a C++ shell could not reuse Kotlin logic and would
   become a second frontend — rejected); its screens are Compose
   Multiplatform native where that supports them, otherwise minimal
   SDL-drawn screens from an enumerated subset (library, settings,
   in-game menu essentials). So rung 3 does **not** claim identical
   screens — §1's same-UX goal applies in full where the shared UI
   runs, and the lowest band gets same data, same settings, same core,
   reduced chrome. Built only if measurements show such a band exists;
   never replaces the shared UI where that runs.
3. **Kotlin/Native linuxArm64 + Compose as the only shell.** No JVM,
   cinterop to core C API is natural; but Compose Multiplatform native
   targets and Material 3 support are far less mature than JVM/Android,
   risking UX divergence for every device to serve the lowest band.
   Rejected as sole shell; adopted as the §5.2 low-band shell.
4. **Shared logic only, separate UIs.** Rejected: same-UX requirement and
   upstream maintenance burden.
5. **Compatibility layer (run Android app as-is).** Rejected: not
   upstreamable, dual-panel/input would be poor.

## 6. Android-unchanged guarantees

- Same application IDs, versioning, signing configs, min/target SDK,
  ABI filters, PGO use, ProGuard rules.
- Settings semantically compatible (XML key ordering is not guaranteed,
  so byte-compatibility is the wrong claim): every prefs file enumerated
  in §2, names/keys/types/values, `hashCode()` derivations, `apply` vs
  `commit` durability, StringSet handling, multi-process (Phantom)
  access unchanged; PR 1 moves access behind a preferences seam whose
  Android actual is the existing code. No migration, no format change.
  Golden fixtures captured from 1.0.4 (not generated by new code),
  including layout Gson JSON, prove it.
- Save/state/cheat/box-art formats and locations unchanged; multiplayer
  protocol unchanged; core C API unchanged in PR 1.
- Invariants, explicitly: no versionCode/versionName bump, Play minSdk
  logic, `${applicationId}` aliases (DefaultIcon/AltIcon/LaunchGame,
  Phantom affinities/processes), `largeHeap`, `allowBackup=false`,
  locale config, R8 rules + JNI `@Keep` FQCNs, `:shared` namespace /
  consumer ProGuard rules / BuildConfig+viewBinding handling specified
  before moves.
- Proof protocol (falsifiable, baseline captured at `437c7f8b` before
  any change, same machine/toolchain, clean builds): per variant
  (debug/release/playStore, `-PqaSigning=true` shared keystore since
  release signing is the maintainer's) — merged manifest, resource
  name→value dump (not IDs), dependency tree, R8 mapping/usage/seeds,
  asset hashes, per-`.so` exported/undefined symbols + `DT_NEEDED`,
  signing-cert digest, APK/AAB size, PGO-applied flag. Pass criteria
  and expected-benign diffs listed up front in the PR. Plus
  upgrade-in-place test: same ID/signing over pre-populated 1.0.4 data
  (fresh-install smoke proves nothing about formats), and minified-
  variant runtime smoke. Characterization tests are written first, on
  unmodified code, before extraction (D7); CI is a separate PR after
  merge, not a commit inside PR 1. Device smoke checklist owed.

## 7. Linux handheld design

- Platform stack: SDL2 is the seam for both shells (JNI from JVM,
  cinterop from Kotlin/Native) — KMSDRM/Wayland/X11, evdev hotplug,
  gamecontroller mapping, rumble, ALSA/Pulse/PipeWire audio. Raw
  KMS/DRM/evdev/ALSA only as documented fallback where SDL2 is absent.
  Session ownership is detected, not assumed: if a frontend/compositor
  holds DRM master, the shell runs as its client or says why it cannot.
- Display: one surface per physical panel where the stack allows
  (second panels may be separate DRM cards, USB displays, differing
  refresh/rotation, touch association — mapped per device, not assumed
  symmetric); single-panel layouts identical to Android's. UI
  composited over the game surface — no second window. Android's
  display modes map explicitly: single → single; external Presentation
  → second panel/HDMI; fold → layout preset; Phantom multi-process →
  **parity exception candidate** (core is a process-global singleton;
  two instances need two processes with IPC — scoped in PR 2 or added
  to D6, not silently dropped).
- Input: gamepad/touchscreen/keyboard-mapped controls via SDL2; DS
  touch through the same layout/touch-mapping domain; hotkey actions
  identical (fast-forward, quick save/load, swap, layout cycle, mic,
  turbo).
- Audio: SDL2 audio out/in; mic absence degrades to the same
  no-mic behaviour Android shows, never a launch failure.
- Launcher/supervisor: a tiny native launcher owns shell selection —
  probes before exec (MemAvailable, session type, `/dev/dri` +
  `/dev/input` permissions, glibc, panels, exec-ability of storage),
  honours flag/env/config override, persists the choice, falls back to
  a more constrained capability profile on OOM-kill/early nonzero exit, and re-probes cheaply every
  launch (card moved between devices, docked HDMI, firmware change).
  First-run-only detection inside a shell that may never start is not
  acceptable. Diagnostics are written by the launcher to a log file
  and surfaced in About.
- Storage: plain paths under a data root (XDG-style or image-defined);
  ROM folders are directories, no SAF; identical data-folder layout to
  Android where formats allow, so a synced folder can serve both
  (decision D5).
- Packaging: handheld-image installable build first (tarball with
  bundled runtime for the JVM shell; the native shell, if measurements
  require it, ships in the same tarball and is selected by the launcher
  or explicit flag); desktop later (D9).
- Distribution (conservative, maintainer-decided): default is
  source-only from the fork — no release artifacts or channels, no
  naming implying an official Linux release, "not an official DraStic
  release" notice in Linux About/README. A tarball adds new
  redistributed components (trimmed JRE/OpenJDK GPL+CE, Skiko/Skia,
  SDL2, Kotlin/Compose Apache-2.0, fonts) each needing notices and,
  where applicable, corresponding source, extending upstream's
  exact-revision practice. Known hard cases named, not flattened:
  AGPL cheat catalog source is not in the frontend repo, so bundling
  `usrcheat.dat` cannot satisfy AGPL conveyance from the repo alone;
  box-art index/images have no blanket license (redistribution is a
  maintainer decision); replacement BIOS is BSD-2, never presented as
  original firmware; OFL fonts constrain subsetting/renaming; converted
  shaders remain derivative works with notices. Contributions offered
  under GPL-3.0-or-later for original code, attribution retained.
- Capability profile, not a floor and not a single rung (D1): capability
  is per-subsystem — memory / CPU / GPU / display / input / audio /
  network — because real handhelds are off-diagonal (strong CPU, low
  RAM; dual panel, weak GPU; no touch; no mic). Each subsystem picks
  its own defaults; named presets (Full / Constrained / Minimal) are
  starting points only. Defaults cover: shell choice, JVM heap/GC/JIT
  flags (heap ≠ RSS: metaspace, code cache, Skia, thread stacks are
  budgeted and measured; too-small heap worsens GC thrash), trimmed
  JRE contents (AWT/fontconfig/cacerts if the shell needs them), box-art
  cache/fetching, UI animations, internal resolution/filter defaults,
  and core knobs (frameskip, compose threads, archive memory limit,
  texture cache, JIT vs interpreter). Every default is
  user-overridable; detection is logged (§7 launcher).
- Architectural prerequisites, distinguished from a spec floor:
  excluded by spec — nothing (D1). Cannot physically run — non-aarch64
  devices unless the core's interpreter backend proves viable (to be
  assessed, not assumed; armv7/MIPS handhelds are otherwise out by
  architecture, and we say so), no GLES2, noexec storage (breaks JVM
  and core JIT), no permission to display/input devices. Each such
  case fails with a named, actionable message, not a silent exit.
- Data contract: on-disk formats are a versioned cross-shell,
  cross-platform contract with golden-file tests — settings (Linux
  writes the same key/value model; where settings physically live on
  each platform and what actually syncs under D5 is specified in PR 1,
  since Android SharedPreferences XML is internal-storage, not synced
  folder), per-game/profile key derivation, atomic writes under power
  loss on SD, FAT/exFAT case behaviour, RA token storage with
  restrictive file permissions (Android uses EncryptedSharedPreferences;
  Linux equivalent named, not assumed).
- CLI launch parity with `LaunchGame` intent for frontends (ES-DE etc.).

## 8. Testing / verification plan

Per owner preference: install toolchains on this machine rather than
leaving work unverified — via a checked-in bootstrap script with pinned
versions/hashes under `~/workspace/tools/` (apt `/usr` installs are
ephemeral and would make §6's baseline irreproducible): JDK 25, Android
SDK 36/NDK 30/CMake 3.22.1, aarch64 cross toolchain against a pinned
sysroot at the oldest target glibc (cross-linking on a newer host
glibc produces binaries that won't start on older handheld firmware —
named risk, §10), SDL2/EGL dev packages, QEMU. First proof is that the
baseline builds at all (future-dated Gradle/AGP/Kotlin/NDK, submodule
init, native third-party fetches); baseline artifacts (APK hashes, R8
mapping) are archived with the PR. Verification boundaries, honestly:
QEMU user-mode smokes the aarch64 core interpreter (JIT exec-memory/
cache semantics unfaithful, timing meaningless); host llvmpipe proves
shader syntax, not Mali/Panfrost behaviour; KMS/EGL/evdev/ALSA/
dual-panel/suspend/thermals/SD-fsync are device-only. QEMU system
aarch64 + virtio-gpu may functionally test the KMS path, with limits
stated. Golden fixtures: arm64-only APK + no device here means
fixtures are hand-authored from code (proving the author's reading,
labelled as such) unless maintainer/device captures are provided.
Cross-language format traps get golden vectors: Java `String.hashCode()`
(Kotlin/Native's is not contractually Java's — native shell implements
Java hash explicitly), search normalization, Gson float formatting,
StringSet ordering, RTC/timezone. Scaling verification (D1): measurement protocol, workload ×
metric × capability point — workloads: shell cold start, 1,000-ROM
library with box art, pause menu during emulation (peak), archive ROM
load; metrics: cold start, RSS/PSS, GC pause distribution, frame
pacing, input latency, audio underruns — with a synthetic/homebrew
corpus (no copyrighted ROMs in fixtures; generated 1,000-ROM library),
repetitions/variance, thermal/governor/AC-vs-battery/resident-frontend/
SD-class/zram controls, and defined terms (cold start = exec to
interactive; pacing from present timestamps; PSS method named).
Minimum device matrix in the PR 2 checklist: single-panel 640×480 and
720p, dual-panel, no-touch, BT + USB pad, HDMI dock, suspend/resume,
SD removal, offline, clock skew; Android: dual-panel, fold, external,
Phantom, minSdk-21 device, Play flavor — each pass/fail. cgroup/QEMU
limits map the
shape of degradation but do not predict A53+Mali+SD+thermal+zram+
resident-frontend reality, so rung/band boundaries are set only after
at least one real low-end reference device is measured. Improvement
targets (never merge-blocking floors) are distinguished from launcher
selection thresholds, which are expressed in launcher-measurable terms
(MemAvailable at launch, SoC/GPU strings) with hysteresis. Genuinely unverifiable
here: real handheld panels/touch/gamepads, dual-panel timing, Android
device behaviour — device checklists owed in both PR bodies, spanning
low-end reference and stronger handhelds. New JVM unit tests for
extracted logic; core host tests for platform/linux file/audio seams
where feasible; parity checklist walked feature-by-feature in PR 2.

## 9. PR plan

Pre-PR 1 spikes (throwaway, results recorded in this doc's PR):
Compose hosting (§5.1 options ii/iii), one real screen (Library)
compiled against the target Compose Multiplatform version, aarch64
Skiko + glibc baseline check. PR 1's extraction shape depends on these;
extracting first and discovering the shell cannot host the UI would
waste the refactor.

PR 1 is split so the maintainer never absorbs dead abstraction:
- PR 1a — independently valuable, mergeable even if Linux is declined:
  version catalog with exact pins (dependency-tree diff proves it;
  lockfile/verification-metadata decision stated), dead-dependency
  audit, characterization tests on unmodified code, pure-logic
  extraction without KMP.
- PR 1b — KMP `:shared`, seams, generated strings (D11: plurals, arrays,
  format args, zh fallback; no duplicate strings in Android APK):
  gated on (i) maintainer agreement via issue (below) and (ii) a
  demonstrable shell prototype from the §5 spikes. Sequencing inside:
  inventory → seam-in-place → move-only commits (rename-detectable, no
  formatting) → one seam/screen per commit, largest last. Exact
  Kotlin/Compose Multiplatform/Android BOM versions are named before
  1b starts; any Android Compose/BOM upgrade is a separate prior PR
  with before/after evidence, never buried in the catalog commit.
  Spike renders Library + a Material3-heavy screen with screenshot
  comparison (tolerance/font/density rules), not compile-only, and
  hosts or prices the Views layout-editor rewrite and the
  EmulatorScreen overlay / lobby / GL-context-sharing surfaces.
- If Linux is declined or the spike fails: 1a stays (it stands alone),
  1b is withdrawn/reverted by us, core changes beyond neutral moves
  never land. Ongoing cost stated in the issue: second platform,
  capability matrix, JRE/SDL packaging, support burden, and who
  maintains it (us, until/unless upstream adopts it).

First upstream contact is an issue, not a PR: blank issues are
disabled, so use the feature-request form (problem / suggestion /
context), disclose downstream interest (thimsy ships SeedlessDS on
Android, wants a Linux DS default), verification limits (no Android
device/handheld here), cost and maintenance offer, full parity matrix,
and link this doc in the fork. Whether the doc lands in-tree is the
maintainer's choice. (This refines D8; still nothing sent until the
owner asks.)
Core repo mirror PR 1 (decision D3) is neutral moves only: header
relocation keeping structs byte-identical, CMake platform selection
defaulting to Android with identical source lists/flags, blob-symbol
audit inventory (133 aliases classified: system-provided /
SDL-provided / shim-required / Android-only; no code change),
standalone core build entry point (today `recon_fn` is defined in the
app's CMake; ownership decided here). Audio-interface redesign (the
declared pull-model does not match the current OpenSL push/queue
pacing state machine) and memory-callback implementation (JIT mirror
rewiring) move to core PR 2, where Linux is the second consumer that
justifies them and Android audio/latency/mic regression can be tested
against a real alternative. §6's "core C API unchanged in PR 1" holds
exactly. Cross-repo sequencing: frontend submodule pin bump is its own
proof commit; no frontend commit points at an unmerged core commit.
Linux JNI/cinterop shim scope (~3.2k lines existing JNI + bridge) is
inventoried in PR 1, built in PR 2.

PR 2 — `linux-port` (stacked on PR 1): scaling prototype (§5.1) → core
`platform/linux` → `:linuxApp` shell (KMS/EGL/evdev/ALSA) with
capability detection + degradation ladder (§7) → feature parity walk →
packaging → docs/roadmap update. Core repo mirror PR 2:
`platform/linux` + CMake selection.

Upstream reviewability: small commits, mechanical vs semantic
separated, sized against the maintainer's review capacity (47 commits,
one merged external PR of +98 lines to date). Upstream's own large
commits are the maintainer's; an external PR must be reviewable in
pieces. No thimsy-specific code, but downstream interest disclosed in
the issue (above). Nothing sent until owner asks.

## 10. Risks / unknowns

- Uncommitted private Linux work upstream (§0) — duplication risk only
  resolvable by contact, which is owner-gated.
- JVM/Compose footprint at the low end of the spectrum (§5 scaling
  prototype). No-floor (D1) means this risk is managed by degradation
  and possibly a native shell for the lowest band, not by dropping
  devices — which is more work than a floor would be, and is accepted.
- Capability detection misclassifying a device (wrong defaults, wrong
  panel/input assumptions) — mitigated by user override for every
  detected default, launcher fallback, and diagnostics logging (§7).
- Compose hosting on KMS (§5.1) and blob-symbol/GL surface in the core
  (§0) are the two largest unknown surfaces; both are spiked/audited
  before the work that depends on them.
- Same-process JVM + core: native crashes/signal-handler conflicts kill
  the UI; process model (in-process vs supervised child) is decided in
  the §5 spike, with the launcher (§7) as supervisor either way.
- Packaging size (JRE + SDL2 + core), install location, exit-code
  contract for frontends, running-as-root assumptions on handheld
  images (device permissions, RA token file) — specified in PR 2,
  measured in the prototype.
- SDL2 variance across firmware (KMSDRM compiled in? patched handheld
  SDLs; SDL3 drift), rotated/portrait panels, 59.826 Hz pacing,
  keyboard/gpio-keys built-in controls, firmware-intercepted keys,
  BT pairing UI absence.
- Archive/ROM/Lua parser security (path traversal, zip-bomb), crash-zip
  contents, D5 sync conflicts when both platforms write states,
  multiplayer version skew and MP restrictions as parity rows.
- Support-matrix explosion (2 shells × capability profile) against a
  single-maintainer repo; upstream velocity vs pinned base — rebase
  cadence stated in the issue.
- glibc/sysroot baseline (§8); D5 sync/no-sync file list is a design
  decision shown in the issue, not deferred to PR 1.
- Core leak-closing touches JIT/memory paths (`mirror.c`, exec memory) —
  highest regression risk on Android; needs careful review + device check.
- Licensing posture still settling upstream (§2) — keep attribution
  exact, distribution conservative.
- No upstream tests/CI: Android-unchanged proof rests on builds, APK
  comparison, new unit tests, and device smoke — weaker than ideal.
- Dual-panel KMS behaviour varies by handheld SoC/driver; single-panel
  must be excellent first.
- Multiplayer discovery without Wi-Fi Direct; cross-play compatibility
  must be tested against WatermelonDS, not assumed.

## 11. Decisions log (2026-12-19)

Resolved with the owner before the review rounds; recommendations were
accepted except D1, which the owner decided against the recommendation.

- D0. Work in the clones (`seedlessds`, `seedlessds-core`) approved,
  including editing/building/committing locally.
- D1. **No hardware floor.** Owner's words: "No hardware floor."
  Overrides the draft recommendation of an RG35XX-class floor.
  Design scales down as far as reasonably possible; RG35XX-class is a
  low-end measurement reference, budgets are targets, degradation is
  graceful (§7 ladder), no device class is excluded by spec.
- D2. UI runtime: gated/scaling-measured KMP+Compose/JVM route (§5.1)
  with native SDL2 shell for any capability band measurements show
  needs it (§5.2); thresholds are scaling measurements, not exclusion.
- D3. Core repo mirrors the two-PR structure (neutral-moves PR 1 as
  refined in round 2, `platform/linux` + audio/memory redesign PR 2).
- D4. Base on latest upstream `main` @ `437c7f8b` (1.0.4).
- D5. Identical data-folder layout on both platforms for synced-folder
  use; folder references per-platform.
- D6. Parity exceptions accepted: updater notify-only/none on Linux,
  no Play services, Wi-Fi Direct rooms replaced by LAN discovery,
  touch controls kept.
- D7. PR 1 adds the first unit tests (characterization first, on
  unmodified code); CI workflow as a separate PR after merge
  (refined in review round 2 — a workflow inside PR 1 runs regardless
  of "optional").
- D8. This doc is PR 1's first commit in the fork; first upstream
  contact is a feature-request issue (round-2 refinement, §9), text
  prepared locally; no upstream contact until the owner asks.
- D9. Packaging: handheld tarball/image first, desktop later;
  distribution conservative given licensing (§2).
- D10. Seams kept compatible with a future WatermelonDS Linux port;
  scope is SeedlessDS only.
- D11. Shared string resources generated from Android `res/values`;
  translator workflow untouched.

New questions created by D1 (none block the architecture; to be
answered by the §5 scaling measurements and device reports, not by
speculation): where the JVM shell stops being viable as memory/CPU
decrease; whether that band is wide enough to justify building the
native shell; per-firmware KMS/evdev/ALSA availability differences
across Anbernic-class images.
