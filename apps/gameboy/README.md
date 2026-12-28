# Game Boy

A Game Boy and Game Boy Color emulator for EVOKER. It runs at 60 fps and skips frames if a
game is too demanding. There is no sound (the calculator has no speaker), no link cable,
and no Game Boy Advance support.

No games are included.

## Install

Install EVOKER first. Then, for each game:

    python3 installer/install.py --game path/to/game.gb

This also installs the emulator if it is missing. It accepts .gb, .gbc and .zip.
--title "NAME" sets the name shown in the list. Reinstalling a game keeps its saves. To
delete a game and its saves:

    python3 installer/install.py --remove-game path/to/game.gb

Deleting GAME BOY in EVOKER also deletes its games and saves.

A game needs free archive space for its ROM, plus some for saves.

## Controls

- Arrows: D-pad
- 2ND: A
- ALPHA: B
- MODE or ENTER: Start
- X,T or DEL: Select
- ZOOM (hold): fast forward
- CLEAR: menu

## Saves

In-game saves are written to the archive about a second after the game saves. "Saved"
appears when it is done. Games with less than 32 KB of save memory are written at most
every 30 seconds, and on exit.

"Save and quit", or 2ND and ON, also stores the current position. The game resumes from
it next time.

"Save state" and "Load state" use one slot per ROM. Loading a state also reverts the
in-game save to the one in the state.

A crash or a removed battery loses everything since the last save.

To copy saves to a computer:

    python3 installer/install.py --backup my-saves

This also writes in-game saves as .sav files for other emulators. Other emulators cannot
use save states or the position from "Save and quit". --restore my-saves puts the backup
back on the calculator.

## Cartridges

Supported: no mapper, MBC1, MBC2, MBC3 with and without clock, MBC5, and the unlicensed
"Pokemon Red-Blue 2-in-1". On the 2-in-1, each game has its own in-game save, but both
share the save state. "Switch game" in the menu returns to its game list.

Cartridge clocks do not advance by whole days while the app is closed, because the
calculator does not store the date.

## Files

- src/gb.c: the emulator
- src/video.c: scaling
- src/store.c: ROMs, saves and settings
- src/main.c: main loop and menu
- mkrom.py: splits a ROM into archive files and stores identical banks once

## Tests

    python3 -m unittest discover -s tests -p test_gameboy.py

- test/host.c runs a ROM on a PC, with scripted buttons and screenshots.
- tests/gameboy/target.py ROM runs the app on an emulated Cortex-M33 and counts
  instructions.

Passes cpu_instrs, instr_timing, mem_timing and halt_bug (Blargg), dmg-acid2 and cgb-acid2
(Matt Currie), and rtc3test.
