# Changelog

## Unreleased (CAMD test build)
- Real MIDI output through CAMD (`music_driver=camd`), for a Roland MT-32, an mt32-pi or General MIDI modules on a MIDI interface. ScummVM's own CAMD driver, so far only built for AmigaOS 4 and MorphOS, is now also built for AmigaOS 3.
- When a game stops with an error, the screen now closes and the message is shown. Before, ScummVM opened its text debugger, which waits for input on the Shell, and the game just looked frozen.

## 2026.4.0-aga4 (2026-11-28)
- SCUMM games: the game's own menu (F5) took up to a minute to appear on a 68020, long enough to look like a freeze. Two causes: the save thumbnail, scaled down with software floating point, and the ScummVM GUI theme, loaded just to read the menu texts. Now the menu opens in a couple of seconds.
- Saved games no longer have a thumbnail picture. Older saves still load.

## 2026.4.0-aga3 (2026-11-28)
- Fixed some comments and docs.

## 2026.4.0-aga2 (2026-11-28)
- Converter: optional standalone LHA (`<game>-standalone.lha`). It holds the game plus its own copy of the right ScummVM executable in a `ScummVM` drawer, so it can be unpacked anywhere on a real Amiga and started with "Play", no install and no assign needed.
- Converter: game drawer names are cut to 25 characters. With 26 the `.info` icon ended up 31 characters long, got truncated on the HDF and no longer matched its drawer ("This drawer cannot be opened").
- HDF disks and standalone archives carry a `Sources.txt` (license, where the sources are).

## 2026.4.0-aga1 (2026-11-27)
First public release.
- Nine executables, one per group of engines, so each fits in 8 MB of Fast RAM: SCUMM v0-v6, SCUMM v7 (Full Throttle, The Dig), Sierra (AGI, SCI up to 1.1, DGDS), Fantasy, Europe, Misc, 90s, Ringworld, MADS.
- Installation floppies with the Install-ScummVM installer, plus add-on floppy sets for the other executables.
- Converter for Windows: recognizes the game from ScummVM's detection tables, picks the executable, converts audio tracks and ScummVM Tools audio, extracts the Remastered editions, writes an LHA archive and/or an HDF disk.
- Per-engine music defaults for a 68020: original Paula music for the Amiga versions, PCjr for Sierra games, PC speaker for Kyrandia and MADS, no AdLib emulation.
- Workarounds for Kickstart 3.1 (broken `IEEESPMul`/`IEEESPDiv` without an FPU), audio fed from a separate process, 68020 assembly for c2p and codec37.
