# Changelog

## 2026.4.0-aga7 (not released yet)
- SCUMM v6 games with the classic costumes: frame skip. These games count their time in frames, so a machine that needs longer than the game gives to a frame plays everything in slow motion; The Black Hole asks for a frame every 34 ms and a 68020 at 14 MHz needed 77 on average. When the game is behind, a frame now runs in full (input, scripts, walking, animations, sound, background and objects) but the characters are not drawn and nothing is copied to the screen; the next frame draws everything that is pending. The Black Hole, same four minutes of test play on a 68020: 58 ms per game frame instead of 77, and 36 to 42 in the lighter rooms, close to the speed the game was made for. The price is fewer pictures per second: about 11 instead of 13 on average in that test. Day of the Tentacle asks for the same 34 ms: five minutes of test play went from 83 to 58 ms per game frame. `amiga_frame_skip` in scummvm.ini: how many frames in a row may go undrawn, 0 to 3 (default 1, 0 turns it off).
- SCUMM v6 games with the classic costumes (Day of the Tentacle, Sam & Max, fan games on that engine such as The Black Hole): the engine redraws in full, in every frame, each character that shares an 8 pixel column with another one. Now only the columns where something changed are restored and drawn again, each character clipped to them. The picture is the same, pixel for pixel: `amiga_actor_redraw=2` checks every frame against the original redraw and logs the differences, `amiga_actor_redraw=0` goes back to the original code. The Black Hole on a 68020 at 14 MHz, scene on the bridge with six characters: about 46 ms per frame instead of 300.
- SCUMM v6, same code: the engine also redraws in every frame a character that is cut by a side of the screen, moving or not. The first room of The Black Hole has one that is 322 pixels wide, so the whole screen was restored, drawn and converted again in every frame. A redraw that would put the same picture in the same place is now left out. That room on a 68020 at 14 MHz with nobody moving: 45-65 ms per frame instead of 390.
- SCUMM games: the script interpreter called the debug output function for every opcode and for every variable it read or wrote, only to find out each time that nothing was to be printed. That is now looked up once per frame. The bookkeeping of the characters, done in every frame, went through all the characters of the game for each 8 pixel column; it now goes through the ones that are in the column. The Black Hole: frames 15 to 30% shorter.
- All games: every 16 or 32 bit value read from game data (`READ_BE_UINT32()` and the like) was put together a byte at a time. ScummVM reads them through packed structs so that any address works, and this compiler turns that into four byte loads and shifts. A 68020 reads a word or a long at any address, so each of them is one instruction now. The executable got 14 KB smaller.
- All games: every 200 frames the screen update added up three whole screens for a trace line that is only written with a debug level. On a 68020 at 14 MHz that was a pause of about 0.3 s, 2% of the time. It now only runs at debug level 5 and up.
- SCUMM games, smaller things from the profile of The Black Hole: the background behind a character was put back with a function call for each row of each 8 pixel column; the characters in a column were looked for bit by bit; three debug lines about resources were prepared for every limb drawn; the shadow table was compared byte by byte for every character with shadow pixels. With the two changes above, the first room of The Black Hole with nobody moving: 43 ms per frame instead of 48.
- SCUMM games with the classic costumes: a wide character drawn at a reduced scale and cut by a side of the screen, with a limb that reaches more than 127 columns from the character's position, had its first step across worked out from a byte outside the scale table (an old slip in ScummVM: the index into the table wraps everywhere but there). What was read depended on what the linker had put next to the table, and the limb could come out one pixel away from the area marked for redraw. The index wraps there too now.
- SCUMM games up to v6: the resource cache was fixed at 550 KB. The Black Hole needs a little more than that in its first room, so it freed and read back from disk four or five resources in every frame. The cache now follows `amiga_resource_cache` (a quarter of the free memory) like Full Throttle and The Dig, when that is more than 550 KB.
- SCUMM games: the pass that ages the cached resources took and released a lock for each of a few thousand entries, at the first resource created in a frame. One lock for the whole pass. With the cache above, walking around the first room of The Black Hole: 90-210 ms per frame instead of 440-580.
- SCUMM v5/v6: the room transition that scrolls the screen moved it pixel by pixel in 40 steps, each with a full c2p. Whole rows are moved at once and the screen goes across in 8 steps.
- SCUMM games: the 68020 column loop only drew scaled characters that fit on the screen. Characters at full size, and scaled ones that go over the top or the bottom of the screen, were still decoded by C code that tests every pixel; they now go through the same loop. The Black Hole, walking around the first room with such a character on screen: drawing characters takes about 28% of the time instead of 38%.
- Screen shake: every step was a c2p of the whole screen. When the picture only goes up by a few rows (what SCUMM does) the screen is now scrolled by the hardware, with no drawing: the screen has a bitmap of its own with 8 spare rows. The Black Hole intro on a 68020 at 14 MHz, the scene on the bridge that shakes: about 73 ms per frame instead of 212. `amiga_hw_shake=0` goes back to drawing; on AROS the shake is drawn as before.

## 2026.4.0-aga6 (2026-12-03)
- SCUMM games: the loop that draws characters at a reduced scale was rewritten: one copy per run byte layout, with pointers and sizes kept in registers. The Black Hole on a 68020 at 14 MHz: frames about 12% shorter than in aga5 (330 ms instead of 377).
- All games: copying the game screen into the backend's buffer, where it is compared tile by tile to skip the c2p of unchanged parts, is now 68020 assembly, one call per rect. Full Throttle demo intro video on a 68020: 102 s instead of 112.

## 2026.4.0-aga5 (2026-12-03)
- Converter: "Audio 22050 Hz" option (`--audio-22050`), off by default. Music tracks and SCUMM speech are converted at 22050 Hz instead of 11025, for a 68030 or better.
- SCUMM games: characters drawn at a reduced scale (v5 and later, AKOS too) are decoded by a 68020 assembly loop that works out the vertical scaling once per limb instead of once per pixel. The Black Hole on a 68020 at 14 MHz: about 20% shorter frames.
- The "Play" icon's tool type `OUTPUT_RATE` sets the audio rate for that game; the Converter writes `OUTPUT_RATE=22050` with the option above.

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
