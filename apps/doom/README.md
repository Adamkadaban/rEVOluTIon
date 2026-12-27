# Doom

The original Doom engine as an EVOKER app. It plays the nine levels of the
shareware episode at 320x200, with demos, automap and saved games. There is no
sound, because the calculator has no speaker.

No game data is included. The installer downloads the shareware `DOOM1.WAD`
(version 1.9) from Debian and checks it. The registered game and Doom II do not fit
in the archive.

## Install

Select DOOM in the installer's app list. To add it to an EVOKER that is already
installed, from the same version of this repository:

    python3 installer/install.py --doom

To use your own copy of the WAD file:

    python3 installer/install.py --doom path/to/DOOM1.WAD

The installer converts the WAD file and stores about 2.6 MB in the archive. On an
empty calculator with all the other apps, that leaves about 200 KB.
Installing again keeps your saved games. To delete Doom, its data and its saved
games:

    python3 installer/install.py --remove-doom

## Controls

- Arrows: move and turn
- `2ND`: fire
- `ALPHA` or `ENTER`: use switches and open doors
- `MODE`: run
- `X,T` and `STAT`: step left and right
- `1` to `7`: choose a weapon
- `9` and `0`: previous and next weapon
- `GRAPH`: map. `+` and `-` zoom, `DEL` turns following the player on and off.
- `Y=` or `CLEAR`: menu
- `WINDOW`: save
- `ZOOM`: load
- `TRACE`: brightness
- `8`: frame rate

To leave, choose Quit Game in the menu.

## Saved games

A saved game takes 13 to 55 KB of the archive. Overwriting one leaves its old copy
behind until the archive is cleaned up, which EVOKER does when you quit Doom and
little space is left. This can take a minute. Do not turn the calculator off while
the message is shown.

## How it fits

The engine runs from the archive and reads graphics and levels there, so RAM only
holds what changes. `mkwad.py` prepares the WAD file for this: it drops sound,
stores repeated graphics once and lays out levels the way the engine reads them.

Doom needs about 380 KB of free RAM. If EVOKER says that it needs more, archive or
delete some variables.

Game logic is unchanged: the three built-in demos stay in step with the original
engine from start to end.

## Build and test

    make -C apps/doom

This writes `bin/doom.evapp`. `evoker/tools/build_all.py` also builds it for the
installer.

- `tests/doom/target.py DOOM1.WAD` runs the package on an emulated Cortex-M33.
- `test/host.c` builds the engine for a computer, to compare demos frame by frame
  and to measure the memory use of every level.

## License

GNU General Public License, version 2 or later. See `LICENSE` and
`../../THIRD_PARTY_NOTICES.md`.
