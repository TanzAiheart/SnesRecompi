# SnesRecompi

**Turn a Super Nintendo or Super Famicom game into a native program for Windows, Linux and Android.**

SnesRecompi is a static recompiler and the runtime that goes with it. It translates a game's
65816 machine code to C, compiles that with a normal C compiler, and runs it against a
software model of the console: picture, sound, DMA, cartridge chips and timing. Code it
could not translate runs in an interpreter instead, so a port works while it is still growing.

It is a framework, not a game. There is no ROM and no game data in here: you bring your own
cartridge dump, and each game is a project of its own that uses this one.

> **Not an official release.** This is TanzAiheart's branch of
> [rages4calm/snesrecomp](https://github.com/rages4calm/snesrecomp), which is a fork of
> [RetroPortingToolKit/snesrecomp](https://github.com/RetroPortingToolKit/snesrecomp) by
> Matthew Stanley (mstan) and contributors. Most of the engine is their work: see
> [Credits](#credits). The licence is [noncommercial](#license).

**Start here:** [your first port](docs/GETTING_STARTED.md) ·
[from ROM to a finished app](docs/NEW_GAME_GUIDE.md) ·
[make an Android app](docs/ANDROID_APP.md) · [which cartridges work](#rom-compatibility)

## How it works

1. **Analyze.** A native (Rust) analyzer follows the ROM's code, tracks the CPU's register
   widths and resolves jumps where it can.
2. **Emit.** The routines it found become C.
3. **Build.** Your compiler turns that, the shared runner and the game's own small amount of
   glue code into one program.
4. **Run.** What was not compiled is interpreted, and a routine cut off at the end of a frame
   continues compiled in the next. Coverage from real play shows what to compile next.

The game's own logic stays the source of truth. It writes to the same hardware registers
as on the console, and every enhancement sits on top and can be turned off.

## What it can do

**On** means a project made with the scaffolder has it without doing anything. **Per game**
means the port has to add something, from a flag to a table of data. **Opt-in** means the
player or the build turns it on.

### Speed

| Feature | | Guide |
|---|---|---|
| Wait loops are skipped to the next event, with the same result as spinning | On | [Idle loops](docs/IDLE_POLL.md) |
| Compiled code is timed per block and resumes after a frame's deadline | On | [Building any ROM](docs/BUILD_ROM.md) |
| Link-time optimization with Clang and ld.lld | On | [Performance](docs/PERFORMANCE.md) |
| Profile-guided optimization | Opt-in | [Performance](docs/PERFORMANCE.md) |
| The game's sound driver compiled to C (2-5% less main-thread CPU on six titles) | Opt-in | [SPC700 recompiler](docs/SPC_RECOMP.md) |
| Native Pace: the game finishes its frame instead of slowing down | Opt-in | [Native Pace](docs/NATIVE_PACE.md) |
| Fast transitions: black, silent frames run without waiting | Per game | [New game guide](docs/NEW_GAME_GUIDE.md#3-make-it-better) |

### Picture

| Feature | | Guide |
|---|---|---|
| Widescreen: 16:9 or as wide as the screen, up to 800 columns | Per game | [Widescreen patterns](docs/WIDESCREEN_PATTERNS.md) |
| Side art for a still picture, made from its own tiles, live or offline | Per game | [P2e](docs/WIDESCREEN_PATTERNS.md#p2e-a-finite-still-picture-continues-from-its-own-tiles), [picture sides](tools/picture_sides/README.md) |
| Mode 7 at up to 64 times the resolution, on the GPU | On with desktop OpenGL, per game on Android | [GPU Mode 7](docs/GPU_HD_MODE7.md) |
| Replacement art for sprites, item icons and text, from a pack the player adds | Per game | [Sprite art](docs/SPRITE_ART.md) |
| Replacement art for whole Mode 1 maps and for Mode 7 maps | Per game | [Map art](docs/MAP_ART.md), [Mode 7 art](docs/GPU_HD_MODE7.md#replacement-art) |
| Shaders: Sharp Shimmerless, CRT Easymode, CRT GDV Mini Ultra Trinitron, and your own `.glslp` presets | Opt-in | [Shaders](runner/assets/shaders/README.md) |
| RetroArch `.slangp` presets on a PC | Opt-in | [Slang shaders](docs/SLANG_SHADERS.md) |
| In-between pictures above 60 Hz | Per game | [Smooth motion](docs/SMOOTH_MOTION.md) |
| Even pacing on displays that are not 60 Hz, VRR, less input lag with vsync | Opt-in | [Frame pacing](docs/FRAME_PACING.md) |
| Blurred borders and colour-blind filters | Opt-in | [Title UI hooks](docs/TITLE_UI_HOOKS.md) |

### Sound and feel

| Feature | | Guide |
|---|---|---|
| MSU-1 music packs | Per game | [MSU-1](docs/MSU1.md) |
| A sound output that will not open is tried again, and a slow one no longer slows the game | On | [Audio output](docs/AUDIO_OUTPUT.md) |
| Rumble from the game's own sound effects | Per game | [Rumble](docs/RUMBLE.md) |
| How late a sound effect is heard, measured (Android) | Per game | [Sound timing](docs/SOUND_TIMING.md) |

### Android app

One tool adds a complete app to a game that already builds on a PC. The game project
only holds what is its own.

| Feature | | Guide |
|---|---|---|
| First screen: choose and check the ROM, import and export the save | On | [Android app](docs/ANDROID_APP.md) |
| Touch controls, hidden while a controller is connected | On | [Android app](docs/ANDROID_APP.md) |
| In-game menu: display, controls, volume, save slots, game speed, FPS | On | [App menu](docs/APP_MENU.md) |
| Enhancements tab, filled by the pack the player adds | Per game | [App menu](docs/APP_MENU.md) |
| Corner map with a full map behind it | Per game | [Android app](docs/ANDROID_APP.md) |
| A tab for the game's own options, such as experience or encounter rate | Per game | [New game guide](docs/NEW_GAME_GUIDE.md#3-make-it-better) |

Needs Android 8 or newer.

### Saves, clocks and playing together

| Feature | | Guide |
|---|---|---|
| Save states in slots, by hotkey on a PC and in the menu on Android | On | [App menu](docs/APP_MENU.md) |
| The battery save is written soon after the game saves | On | [`sram_autosave.h`](runner/src/desktop/sram_autosave.h) |
| A cartridge clock that keeps real time, with a tab to skip a game's waits | On, the tab per game | [Cartridge clock](docs/CART_CLOCK.md) |
| "Report a problem": the player sends one zip that opens at the same moment (F9 on a PC) | Per game | [Problem reports](docs/PROBLEM_REPORTS.md) |
| Online play with delay sync, or rollback | Per game, rollback opt-in | [Netplay](docs/RECOMP_NET.md), [rollback](docs/ROLLBACK.md) |
| Super Multitap, up to eight players | Opt-in | [Multitap](docs/MULTITAP.md) |
| RetroAchievements, casual mode only | Per game: the port adds the sign-in | [`snes_ra.h`](runner/src/achievements/snes_ra.h) |

Rollback and the multitap work but have not been through long play sessions.

### Mods and changes

| Feature | | Guide |
|---|---|---|
| `.snesmod` packages with options; they hold data only, never code | On, content per game | [Making mods](docs/MOD_AUTHORING.md), [format](docs/MOD_PACKAGES.md) |
| Translations at run time, with the ROM left as it is | Per game | [Localization](docs/RUNTIME_LOCALIZATION.md) |
| A routine replaced by your own C function | Per game | [`hle_func`](docs/HLE_FUNC.md) |
| Hooks at an instruction, or a changed operand | Per game | [Hooks](docs/MOD_HOOK.md), [operands](docs/MOD_OPERAND.md) |

### Tools for porting

| Tool | What it does |
|---|---|
| [`tools/build_rom`](docs/BUILD_ROM.md) | One command from a ROM to a native project that runs |
| [`tools/new_project`](tools/new_project/README.md) | Makes the project for a port you will maintain |
| [`tools/new_android`](docs/ANDROID_APP.md) | Adds the Android app to it |
| [`tools/compile_list`](docs/COMPILE_LIST_SEEDING.md), [`tools/grow_native.py`](docs/GAME_PROJECT_SETUP.md) | Find routines to compile, from the ROM or from play |
| [`tools/gap_bracket.py`](docs/GAP_BRACKET.md) | How much of the game's code is native, and why the rest is not |
| [`tools/playtest`](tools/playtest/README.md) | Plays by script and compares two builds picture by picture |
| [Oracle](docs/ORACLE.md) | Checks compiled code against the interpreter while the game runs |
| [Marks](docs/PLAYTEST_MARKS.md) and `tools/replay.py` | One key keeps the moment something looks wrong; the same buttons then prove the fix |
| [Headless gates](docs/HEADLESS_GATES.md) | Long checks without a window, faster than real time |
| [Function tester](docs/FUNC_DIFF.md), [instruction fuzzer](docs/INSN_FUZZ.md) | Find where compiled and interpreted code disagree |
| [`tools/envvars.py`](docs/ENV_VARS.md) | Every environment variable the code reads |

## What it cannot do yet

- **It is not an emulator you drop a ROM into.** A new game needs its own setup, testing and
  usually some glue code before it is a good port.
- **There is no in-game menu on a PC.** Hotkeys and `config.ini` work there. The older menu,
  save-state browser and rewind are left out; `-DSNESRECOMP_OLD_MENUS=ON` builds them again.
- **Widescreen, art packs, rumble and maps are never automatic.** Each game has to say where
  its map, sprites and sounds are.
- **It is beta software.** Interfaces change, so game projects pin a commit.

## What this fork adds

Three layers, newest first. The guides above cover all of them.

| Where it was made | What it added |
|---|---|
| **This branch** (TanzAiheart) | The shared Android app, its menu and `new_android`; art packs for sprites, text, Mode 1 maps and Mode 7; Mode 7 on OpenGL ES 3; SPC7110 and RTC-4513 cartridges and the real-time clock; rumble; corner map; fast transitions; Android sound timing; the playtest and picture-side tools; fixes to frame timing |
| **[rages4calm's fork](https://github.com/rages4calm/snesrecomp)** | Skipped wait loops and compiled resume; Native Pace; frame pacing and smooth motion; the SPC700 recompiler; `.slangp` and Android shaders; problem reports; marks and replay; the oracle, function tester and fuzzer; `build_rom` and `compile_list`; the RetroAchievements client; much of the widescreen guide |
| **[The official project](https://github.com/RetroPortingToolKit/snesrecomp)** | The recompiler, analyzer and runner; the console and cartridge chips; netplay, mods, MSU-1, localization, HD Mode 7, the desktop host and the project scaffolder |

This branch includes the official main branch up to commit `7ef57e08` (22 December 2026).

## ROM compatibility

"Supported" means the analyzer and the runner understand the cartridge. The game still needs
its own port.

| Cartridge or chip | Status | Notes |
|---|---|---|
| LoROM, HiROM, FastROM | **Supported** | With battery saves. `.sfc`, and `.smc` with a copier header. |
| Cx4 | **Supported** | *Mega Man X2* and *X3*. No firmware file needed. [Notes](runner/src/snes/CX4_NOTES.md) |
| Super FX / GSU | **Supported** | Tested with *Star Fox*; other games have not been checked one by one. |
| DSP-1 / DSP-1B | **Supported** | *Super Mario Kart*. Builds use the firmware-free model unless you pass `-DSNESRECOMP_DSP1_IMPL=LLE`, which needs your own firmware dump. [Notes](docs/DSP1_IMPLEMENTATIONS.md) |
| SA-1 | **Supported** | *Super Mario RPG*. [Notes](runner/src/snes/SA1_NOTES.md) |
| MSU-1 | **Supported, per game** | [Notes](docs/MSU1.md) |
| ExHiROM | **Experimental** | Up to 8 MiB; tested with made-up ROM images only. |
| S-DD1 | **Experimental** | Made for *Star Ocean*. |
| SPC7110, with or without RTC-4513 | **Experimental** | *Tengai Makyou Zero* has been played from the start to the Crane Nation, not to the end. [Notes](runner/src/snes/SPC7110_NOTES.md) |
| DSP-2, DSP-3, DSP-4, OBC-1, ST010, ST011, ST018, S-RTC | **Not supported** | |
| BS-X, Sufami Turbo, Super Game Boy | **Not supported** | |

Treat anything not in this table as unsupported, even if it starts.

## Getting started

You need Git, Python 3.11 or newer, CMake, Ninja, a C and C++ compiler (Clang or GCC; the
shared build commands use MinGW on Windows) and Rust 1.85 or newer. SDL3 can be downloaded
by the build.

```sh
git clone --recurse-submodules https://github.com/TanzAiheart/SnesRecompi.git
cd SnesRecompi
python3 tools/new_project/probe_rom.py game.sfc      # what is on this cartridge?
tools/build_rom/build_rom.sh --rom game.sfc          # try it: a native build in ./work-game
```

`build_rom.sh` needs Clang and the SDL3 development files. It is for trying a ROM. For a port you want to keep:

1. [Your first port](docs/GETTING_STARTED.md): make the project.
2. [Project setup](docs/GAME_PROJECT_SETUP.md) and [building and packaging](docs/TITLE_BUILD.md).
3. [From ROM to a finished app](docs/NEW_GAME_GUIDE.md): the order that worked, with a check for each step.
4. [The Android app](docs/ANDROID_APP.md).

Also useful: [environment variables](docs/ENV_VARS.md), [SDL backends](docs/SDL_BACKENDS.md),
[code generation without a window](docs/LOCAL_CODEGEN_SDK.md).

## Games

Games live in their own repositories. The official project keeps
[a list of them](https://github.com/RetroPortingToolKit/snesrecomp#games), with downloads.
Those ports use their own version of the framework, so they do not have everything on this page.

## Architecture

| Path | What is in it |
|---|---|
| `recompiler/` | The reference analyzer and the C emitter (Python) |
| `recompiler-rs/` | The native analyzer (Rust) |
| `runner/` | CPU state, memory, hardware, interpreter, desktop and Android host |
| `android/` | The shared Android app (Java) |
| `tools/` | Project setup, generation, building, testing and debugging |
| `cosim/`, `fuzz/`, `tests/` | Comparison runs, fuzzers and tests |
| `lib/`, `external/`, `third_party/` | Other projects this one uses: see [Credits](#credits) |

How it works inside: [native and interpreted code](docs/MULTI_TIER.md),
[analysis rules](docs/LLE_FIRST_ANALYSIS.md), [frame loops](docs/FRAME_MODEL_HOSTS.md),
[runtime checks](docs/TRIPWIRES.md), [launcher](docs/LAUNCHER_DESIGN.md),
[drawing layers on the host](docs/HOST_OVERLAY_EXTRACTION.md).

## Reference debugging

SNESRecomp has two complementary reference paths. Both are developer tools and
are excluded from release packages and normal game builds.

| Tool | Reference boundary | Best use |
|---|---|---|
| [`tools/snesref/`](tools/snesref/) | Loads an independently developed bsnes, Snes9x, or other libretro core at runtime. | Validate framebuffer output, audio, inputs, frame timing, and memory behavior without sharing SNESRecomp's device implementation. |
| [`cosim/ref_driver.c`](cosim/ref_driver.c) + [`tools/snes_cosim.py`](tools/snes_cosim.py) | Runs `interp816` in a separate process against the same runner devices and exposes the same `SNES_COSIM_PORT` TCP protocol as a recompiled co-sim target. | Find the first CPU/runtime divergence with full-state and per-subsystem hashes. |

Use `snesref` when the symptom could be in a shared PPU, APU, cartridge, or
coprocessor model. Use the TCP co-simulation path to localize a difference
between recompiled 65816 execution and interpreted execution. A clean internal
co-sim is not proof that rendering or audio matches hardware because both sides
intentionally share those device implementations.

### Independent libretro reference

Build the small SDL2 frontend, then provide an emulator core DLL and a legally
obtained ROM at runtime:

```powershell
cd tools\snesref
.\build.bat

$env:SNESREF_FAST = "1"
$env:SNESREF_FRAMES = "1800"
$env:SNESREF_TRACE_FILE = "wram.jsonl"
$env:SNESREF_WAV = "reference.wav"
.\snesref.exe C:\cores\bsnes_libretro.dll C:\roms\game.sfc
```

For reproducible gameplay, set `SNESREF_INPUT_FILE` to a text file containing
`start-frame:duration:hex-mask`, one event per line. The mask layout is
`B,Y,Select,Start,Up,Down,Left,Right,A,X,L,R` from bit 0 through bit 11. Frame
dumps are controlled by `SNESREF_FRAME_DUMP_DIR` and the optional
`SNESREF_FRAME_DUMP_FROM`, `_TO`, and `_STEP` variables. See
[`tools/snesref/README.md`](tools/snesref/README.md) for the complete capture
interface.

The frontend source and MIT-licensed `libretro.h` are tracked. Emulator cores,
SDL binaries, ROMs, firmware, captures, and `snesref.exe` are not tracked or
included in releases. In particular, bsnes is GPLv3 and Snes9x has a
non-commercial license; developers supply either one separately.

### Internal TCP co-simulation

The reference-only target does not need a game checkout:

```powershell
cmake -S cosim -B build\cosim-ref -G Ninja `
  -DSNES_COSIM_REF_ONLY=ON `
  -DCMAKE_BUILD_TYPE=RelWithDebInfo `
  -DCMAKE_C_COMPILER=C:/msys64/mingw64/bin/gcc.exe `
  -DCMAKE_MAKE_PROGRAM=C:/msys64/mingw64/bin/ninja.exe
cmake --build build\cosim-ref --target smw_cosim_ref

.\build\cosim-ref\smw_cosim_ref.exe C:\roms\game.sfc `
  --frames 1800 --final-frame-dump reference.raw
```

Despite its historical target name, `smw_cosim_ref` is the game-neutral
interpreter side. For lockstep comparison, build the game-specific A-side
co-sim target and let the coordinator launch both processes:

```powershell
python tools\snes_cosim.py `
  --a-cmd "build/cosim/smw_cosim.exe C:/roms/smw.sfc" `
  --b-cmd "build/cosim/smw_cosim_ref.exe C:/roms/smw.sfc" `
  --stride 1 --max 3600
```

The coordinator injects separate `SNES_COSIM_PORT` values, advances both
servers at deterministic checkpoints, and stops at the first full-state
divergence. Run the A-vs-A, B-vs-B, fault-injection, and hash-audit gates in
[`docs/COSIM.md`](docs/COSIM.md) before trusting an A-vs-B result.

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md). Put a game's own addresses and behaviour in its own
repository, and what any game could use here. Never add ROMs, saves, game art, firmware
or signing keys.

## Credits

This engine exists because of other people's work. Full notices and licence texts are in
[THIRD_PARTY_ATTRIBUTION.md](THIRD_PARTY_ATTRIBUTION.md).

### The engine

- **[Matthew Stanley (mstan)](https://github.com/mstan)** created SNESRecomp and is its main author
  and copyright holder, now with the
  **[RetroPortingToolKit](https://github.com/RetroPortingToolKit)** team.
- **[rages4calm](https://github.com/rages4calm)** made the fork this branch is built on.
- **Alex Vanderveen ([TechnicallyComputers](https://github.com/TechnicallyComputers))** is the
  second-largest author of the official project and a copyright holder of its presentation core.
- **[TanzAiheart](https://github.com/TanzAiheart)** maintains this branch.
- **Everyone else in the commit history:** TimeLincoln, r-bin, pogoflow, FS, Jr, Txema León, CJ,
  Sergio Manzur, Cellenseres, danilo-chrystian-3, John Wade Dickson III, Nicktendonick,
  Carl Prewitt Jr., Tom McDonald, navjack, nesdeq, tamcdonald42, ArthurReboulSalze, Craig Shaw,
  David C, LunarLaurus, Mauricio, Michael Pentz, Sparda, SupraBT and testsenvergonha-sys.
- **Colin Curtin ([perplexes](https://github.com/perplexes/snesrecomp))** wrote the Rust decoder the native
  analyzer started from.
- **[Derrick Gold](https://github.com/DerrickGold/ar-recomp)** wrote the layer extraction this engine uses,
  and the Go port that showed how much faster a compiled analyzer is.

Much of the code, on this branch most of it, was written with AI coding tools, mainly Claude.
The commit history says where.

### What it is built on

| Project | Used for | Licence |
|---|---|---|
| [snesrev](https://github.com/snesrev) (zelda3, smw) | The C runner, the widescreen PPU, configuration and input | MIT |
| [LakeSnes](https://github.com/angelo-wf/lakesnes) by angelo_wf (elzo_d) | The console's hardware core and the 65816 interpreter | MIT |
| [ares](https://github.com/ares-emulator/ares) by the ares team, Near and others | Cx4, DSP-1, SA-1, Super FX, SPC7110 and RTC-4513. Its SPC7110 decompressor is by neviksti and talarubi | ISC |
| Andreas Naive's S-DD1 research, through bsnes-plus and [StarOceanSNESRecomp](https://github.com/SupraBT/StarOceanSNESRecomp) | S-DD1 decompression | Public domain |
| [psxrecomp](https://github.com/mstan/psxrecomp) and [gba-recomp](https://github.com/JRickey/gba-recomp) | Screen colours, on-screen messages, the save-state panel | PolyForm Noncommercial; MIT or Apache-2.0 |
| [SMWDisX](https://github.com/IsoFrieze/SMWDisX) by IsoFrieze, after mikeyk and loveemu | Names and facts about *Super Mario World*, as a reference. No code | No licence given |
| [recomp-net](https://github.com/RetroPortingToolKit/recomp-net), [rbengine](https://github.com/RetroPortingToolKit/rbengine) and the shared recomp cores | Netplay, rollback, sound delivery, input, mods, saves, presentation | MIT; some parts noted in each |
| [SDL](https://github.com/libsdl-org/SDL) | Window, input and sound | zlib |
| [rcheevos](https://github.com/RetroAchievements/rcheevos) | RetroAchievements | MIT |
| [librashader](https://github.com/SnowflakePowered/librashader) | `.slangp` shaders. Only its headers are here | MIT headers, MPL-2.0 library |
| [stb_image](https://github.com/nothings/stb), [glLoadGen](https://github.com/Alfonse/glLoadGen), [Lua](https://www.lua.org/) | Loading images, loading OpenGL, optional scripting | MIT or public domain, MIT, MIT |

**Shaders:** Sharp Shimmerless by zadpos (public domain), CRT Easymode by EasyMode (GPL) and
CRT GDV Mini Ultra Trinitron by guest(r) with work by DariusG (GPL 2 or later).

Checking a fix with the report itself is an idea from [Triforge](https://github.com/Lejiww/Triforge) by Lejiww.

## License

The engine's original code is under the [PolyForm Noncommercial License 1.0.0](LICENSE),
Copyright © 2026 Matthew Stanley. In short: **no commercial use.** [PERMISSIONS.md](PERMISSIONS.md) also
allows voluntary donations, sponsorships and advertising, as long as paying never buys access.
For a commercial licence, ask him at <https://1379.tech>.

The projects under [What it is built on](#what-it-is-built-on) keep their own licences.

**If you give a build to anyone,** put [LICENSE](LICENSE), [PERMISSIONS.md](PERMISSIONS.md) and
[THIRD_PARTY_ATTRIBUTION.md](THIRD_PARTY_ATTRIBUTION.md) in it: it contains code whose licences ask for that.
The shaders' licence text is in their folder and has to stay there.

Super Nintendo, Super Famicom and the games named here belong to their owners. This project
is not connected with or approved by Nintendo or any game's publisher.
