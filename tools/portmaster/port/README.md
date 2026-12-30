# Jill of the Jungle — PortMaster WIP

An experimental AArch64 port of the three episodes of *Jill of the Jungle*
(Epic MegaGames, 1992), rebuilt from an analysis of the original programs. The
game is playable on a PC. This package starts on a console with muOS, but **no
full trial has been reported yet**.

Apart from the screenshots of its cover, no original code, DOS executable, level,
artwork, music, or other game data is included. The device must provide SDL2 and glibc 2.28 or
newer.

## Install

1. Extract `Jill of the Jungle.sh` into `ROMS/Ports/` and the complete
   `jill-of-the-jungle/` directory into `ports/` on the same SD card.
2. Copy the files of your own original game into
   `ports/jill-of-the-jungle/data/`. For each episode `N` (1, 2 or 3) you need
   `JJFILEN.EXE`, `JILLN.SHA`, `JILLN.VCL`, `JILLN.CFG`, the levels ending in
   `.JNN`, the songs (`*.DDT`), the demos (`*.MAC`, `*.DEM`) and the shared
   `JILL.DMA`. One complete episode is enough. With several, `JJFILE0.EXE` adds
   the original selection screen.
3. Launch the port. If it does not start, read
   `ports/jill-of-the-jungle/log.txt`.

The DOS programs are read as data and are never executed.

## Controls

| Button | Action |
| --- | --- |
| D-pad / left stick | Move, climb, look up and down, choose in menus |
| A | Jump, confirm |
| B / X | Throw, shoot |
| Y | Help |
| Start | Game menu: save, restore, options, help, quit |
| Select | Quit, leave a menu |
| Stick click (L3 / R3) | Options |
| M + Start, or Select + Start | Leave the game |

In the main menu, Start opens the options: music, sounds, their volumes, mute,
speed, widescreen, smooth pixels and keyboard controls. On a volume, left and
right change it. In other menus, it confirms. When Jill carries the bag of coins, the game menu also
offers to drop it.

To name a saved game: up and down change the letter, right adds one, left
removes it, A confirms.

Music and sounds can each use the Sound Blaster or the PC speaker. PC speaker
music is an addition of this port.

Saved games, scores and settings are kept in `ports/jill-of-the-jungle/conf/`.

## Updates

If you agree, the game looks for a new version on GitHub when it starts, and can
install it over Wi-Fi. `data/` and `conf/` are never touched. The launcher
`Jill of the Jungle.sh` is not updated. If the search fails, `log.txt` says why.

## Artwork

`cover.png` and `screenshot.png` are made of screenshots of this port running with
the original files; the pictures in them belong to the owners of the game.
PortMaster copies them to the catalogue of muOS, which shows them in the list of
ports. After an install by hand, copy them yourself, both renamed to
`Jill of the Jungle.png`: `cover.png` to
`MUOS/info/catalogue/External - Ports/box/` and `screenshot.png` to `preview/`
beside it.

`tools/portmaster/make_art.py` builds the cover from the screenshots.

## Build

From the root of the source tree, with Python 3.10 or newer and CMake:

```sh
python3 -m pip install -r tools/requirements-portmaster.txt
python3 tools/portmaster/build.py
python3 tools/portmaster/package.py --allow-wip
python3 tests/test_portmaster.py
```

The build uses Zig 0.16.0 and the SDL 2.0.12 headers, both pinned, and targets
`aarch64-linux-gnu.2.28`. SDL2 is linked through a stub that is never packaged.
`package.py` checks the build information, both ELF files and an exact list of
files before it writes a reproducible ZIP in `dist/`.

Licenses and notices are in `jill-of-the-jungle/licenses/`.
