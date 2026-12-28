# Jill of the Jungle — RECOMP

A reconstruction of the *Jill of the Jungle* engine (Epic MegaGames, 1992) in **C++20/SDL2**, for Windows, Linux and, experimentally, PortMaster AArch64 handhelds.

> **Status: playable.** All three episodes run from the main menu to the end of the game: levels, enemies, transformations, music, sounds, demos, high scores and saved games. The demos recorded with the original game replay identically, with one exception: demo 2 of episode 2, which appears to have been recorded with version 1.0, whose demon rules differ. No episode has been played from start to finish by a person yet, and the PortMaster version is experimental: it starts on a console with muOS, but no full trial has been reported.

## Playing

1. Download the latest version from the [Releases](https://github.com/sebsebseb1982/jill-of-the-jungle-recomp/releases) page, or [build it from source](#building):
   - Windows: `jill-of-the-jungle-X.Y.Z-windows-x64.zip` — SDL2 is built into the executable; requires the *Visual C++ Redistributable* 2015-2022 x64;
   - Linux: `jill-of-the-jungle-X.Y.Z-linux-x64.tar.gz` — requires SDL2 (`sudo apt install libsdl2-2.0-0`, or your distribution's equivalent);
   - handhelds (PortMaster, experimental): `jill-of-the-jungle-X.Y.Z-portmaster-aarch64.zip` — see [`tools/portmaster/port/README.md`](tools/portmaster/port/README.md).
2. Copy the files from your own copy of the game into `data/`. File name case is ignored.
3. Run `jill-recomp`. If several episodes are present, the original selection screen asks which one to play. It is read from `JJFILE0.EXE`; without that file, a plain menu replaces it.

Checksums are in `SHA256SUMS`.

| Action | Keyboard | Gamepad |
| --- | --- | --- |
| Move, climb, look | arrow keys or numeric keypad | D-pad or left stick |
| Jump | Shift | A |
| Throw, shoot | Alt or Ctrl | B or X |
| Game menu | F10 | Start |
| Drop the bag of coins | Space | game menu |
| Help | F1 | Y |
| Options | F2 | game menu, or click a stick |
| Save / restore | S / R | game menu |
| Music and sound volume | F2, then left / right | game menu, then Options |
| Mute sounds, slow down | N, T | game menu, then Options |
| Pause | P | Start |
| Confirm / quit | Enter / Esc | A or Start / Back |
| Full screen | Alt+Enter or F11 | game menu, then Options |

**Start** opens the game menu during play: continue, save, restore, options, help, quit, and drop the bag when Jill carries one. In the main menu, it opens the options. In every other menu, it confirms. Full screen is not offered when the game was started with `--fullscreen`.

On a gamepad, saved games are named with the D-pad: up and down change the letter, right adds one, left removes it.

### Choosing your keys

**Controls**, in the options, gives another key to each move, to the jump and to the throw: choose a line, then press the key. Escape cancels, and *Original keys* restores the keys of the table above. F1, F2, F10 and F11 cannot be chosen.

These keys only count in play. The menus always use the arrow keys, Enter and Escape. A letter you choose no longer gives its usual command in play: if S moves Jill, save from the game menu (**F10**). The buttons of a gamepad cannot be changed.

### Widescreen

**Widescreen**, in the options, fills the window or the screen, whatever its shape, by showing more of the level on both sides: 16:10, 16:9, 21:9, 32:9... It is an addition: the original picture is 4:3. It follows the window when you resize it. A window narrower than 4:3 is filled by stretching the original picture.

Demos replay identically at any width. When you play, shots go on to the edge of the picture. Up to 16:9, enemies wake up where they did in the original; on a wider screen, they wake up as soon as they are visible.

### Smooth pixels

**Smooth pixels**, in the options, redraws the staircases of the picture as slanted edges, without blurring it. It is an addition, off by default: it only changes how the picture is enlarged, not the game. The rules are those of Hyllian's xBR filter.

### Sound Blaster or PC speaker

The options (**F2**, or **Start** on a gamepad), in the main menu or during play, set the music (Sound Blaster, PC speaker or off) and the sounds (Sound Blaster or PC speaker) separately. The choice is remembered. It can also be made at launch:

```sh
jill-recomp --music speaker --sounds soundblaster
```

The PC speaker sounds are those of the original game, including the tune specific to each level. **PC speaker music is an addition**: without a Sound Blaster, the original game had no music. It is played as arpeggios from the same scores.

### Volume

**Music volume** and **Sound volume**, in the options, are set separately, from 0 to 100% in steps of 10: put the cursor on the line, then press left or right. Enter, or A on a gamepad, also raises the volume, and goes back to 0 after 100%. Both are additions, remembered from one game to the next; 100%, the default, is the balance of the original.

### Updates

At its first start, the game asks whether it may look for a new version each time it starts. If you agree, it asks GitHub for the latest release, and sends nothing about you. A new version then appears in the main menu, as *Update*: the game downloads it, checks its SHA-256, replaces its own files and starts again. Nothing is installed without your agreement, and the `data/` directory, saved games and settings are left alone.

**Updates**, in the options of the main menu, changes your answer or looks for a new version at once. `--offline` prevents any access to the network.

If the game cannot write in its own directory, it offers the web page of the new version instead. Linux needs `libcurl`, which most distributions have. Versions built from source do not update themselves. On a handheld, updates need Wi-Fi and the `libcurl` of the system, and the launcher `Jill of the Jungle.sh` is not replaced.

### Saved games

The `data/` directory is never modified. Saved games, high scores and settings go to the user's data directory, or to the one given with `--saves`. Original saved games found in `data/` are recognized.

## Principle

Like the reference projects *Crusader: No Remorse — DECOMP* and *3D Ultra Minigolf — RECOMP*, this repository must not distribute the files of the commercial game. You need your own original copy. The DOS executables are **analyzed statically with Ghidra and never run** by the project's tools.

Three executables are currently recognized by their SHA-256:

| Episode | Executable | SHA-256 |
| --- | --- | --- |
| 1 — *Jill of the Jungle* | `JJFILE1.EXE` | `8573cb9cb0f633a5670560d658bfa1bc85b8523331e8f476ef4b64151a030351` |
| 2 — *Jill Goes Underground* | `JJFILE2.EXE` | `b3ad6b7affa79a6ad655ccad1971c202ea7f16d4ff42b7c3141338e411e15d10` |
| 3 — *Jill Saves the Prince* | `JJFILE3.EXE` | `dcd514bde1d08068e314d6c7a821d364faba43db0ffabb909f7f2d1755bf6c28` |

The selection screen comes from `JJFILE0.EXE` (`b6711c00cff1d9962725816af70f43307e45f5fe4258a304fe3066ffc45c6153`), which is optional. Its order catalog is not reproduced: *Ordering Info* opens the ordering page of the game instead.

A single game logic serves all three episodes. What sets them apart (texts, menus, tables) is read from the executable you provide.

## Platform status

| Platform | Status |
| --- | --- |
| Windows x64 | builds, 14 tests passed locally, launched with the real video and audio drivers |
| Linux x64 | builds and passes the tests that need no game files in CI; never played |
| PortMaster AArch64 | binaries built and inspected, reproducible ZIP package; starts on a console with muOS; **no full trial reported** |

## Building

Requirements: CMake 3.21+ and a C++20 compiler (Visual Studio 2022, GCC 11+ or Clang 14+). SDL2 is looked up on the system, then downloaded and built if missing.

```powershell
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

On Linux:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

To build only the core and its tests, without SDL2:

```sh
cmake -S . -B build-core -DJILL_BUILD_SDL=OFF
cmake --build build-core
ctest --test-dir build-core --output-on-failure
```

## Useful commands

```powershell
# Identify the game files
.\build\Release\jill-data.exe --check-data data

# Launch an episode directly
.\build\Release\jill-recomp.exe --episode 2

# All options
.\build\Release\jill-recomp.exe --help
```

On Linux, the executables are `build/jill-data` and `build/jill-recomp`. For PortMaster, see [`tools/portmaster/port/README.md`](tools/portmaster/port/README.md).

## Reverse engineering with Ghidra

The scripts in `tools/analysis` need Python, Ghidra 12.2 and JDK 25. `run_ghidra.sh` runs on Windows, in Git Bash. From the project root:

```sh
export GHIDRA_HOME='C:/path/to/ghidra_12.2_PUBLIC'
export JAVA_HOME='C:/path/to/jdk-25'
tools/analysis/run_ghidra.sh
python tools/analysis/show_function.py 1 msg_apple
```

Analysis output contains decompiled code and is not published in this repository.

## Architecture

- `src/core`: reading of files and executables, with bounds checking; updates;
- `src/engine`: 320×200 indexed image, viewports, fonts and windows;
- `src/game`: rules, objects, levels, menus and saved games;
- `src/audio`: CMF player, OPL emulation, digitized sounds and PC speaker;
- `src/platform`: SDL2 window, keyboard, gamepad and audio — the only place that knows about SDL — and network;
- `tools/analysis`: static analysis tools; `tools/portmaster`: AArch64 build and package.

## Versioning

Versions are calculated automatically from [Conventional Commits](https://www.conventionalcommits.org): `fix:` increments the patch version; `feat:` and breaking changes increment the minor version. Every release is built and tested on Windows and Linux. See [docs/RELEASING.md](docs/RELEASING.md) for details.

## Contributing and support

Contributions are welcome; see [CONTRIBUTING.md](CONTRIBUTING.md) for the full guide. To report a bug or suggest an improvement, [open an issue](https://github.com/sebsebseb1982/jill-of-the-jungle-recomp/issues/new/choose). To support the project financially, see [SPONSORING.md](SPONSORING.md).

## License and rights

New code and documentation are released under the **GNU GPL v3 or later**; see `LICENSE` and `THIRD_PARTY_NOTICES.md`. The Nuked OPL3 emulator is under the LGPL 2.1 or later. *Jill of the Jungle* and its data remain the property of their respective owners. This project provides no original executable, images, sounds or levels, apart from those seen in the screenshots of the PortMaster cover. Any generic PortMaster tools adapted from the reference projects are subject to the same GPL obligations and are credited in the notices.
