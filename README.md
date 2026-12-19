# ScummVM 2026.4.0 for AGA Amigas

Unofficial port of ScummVM 2026.4.0 to the Amiga 1200 and the other AGA machines, running on plain AmigaOS 3.1. No RTG card, no SDL, no AHI: it opens a 256-color AGA screen, plays through `audio.device` on Paula and reads the keyboard and mouse from Intuition.

All the engines together don't fit in 8 MB of Fast RAM (the common core alone is about 2.35 MB), so the engines are split over nine executables. They share the same configuration and saved games. The list is in [`variants.txt`](variants.txt).

| Executable | Engines | Games | Size |
|---|---|---|---|
| `ScummVM` | SCUMM v0-v6 | Maniac Mansion to Day of the Tentacle and Sam & Max | 3.7 MB |
| `ScummVM-v7` | SCUMM v0-v7 | the above plus Full Throttle and The Dig | 4.0 MB |
| `ScummVM-Sierra` | sci, agi, dgds | King's Quest, Space Quest, Leisure Suit Larry, Police Quest, Quest for Glory, Laura Bow, EcoQuest (AGI and SCI up to SCI1.1), Rise of the Dragon, Heart of China, Willy Beamish | 4.1 MB |
| `ScummVM-Fantasy` | kyra, agos, saga, queen | Kyrandia 1-3, Simon the Sorcerer 1-2, Elvira 1-2, Waxworks, Inherit the Earth, Flight of the Amazon Queen | 4.0 MB |
| `ScummVM-Europe` | gob, parallaction, cine, teenagent, drascula, cruise | Gobliiins 1-3, Ween, Bargon Attack, Future Wars, Operation Stealth, Cruise for a Corpse, Nippon Safes, Teen Agent, Drascula | 4.0 MB |
| `ScummVM-Misc` | sky, lure, dreamweb, chewy, hugo, tucker, voyeur, lab, made, draci, cge, cge2 | Beneath a Steel Sky, Lure of the Temptress, DreamWeb, Chewy, Hugo 1-3, Bud Tucker, Voyeur, Labyrinth of Time, Return to Zork, Dračí Historie, Soltys, Sfinx | 3.8 MB |
| `ScummVM-90s` | sherlock, access, tinsel, illusions | Serrated Scalpel, Amazon: Guardians of Eden, Martian Memorandum, Discworld, Duckman | 3.8 MB |
| `ScummVM-Ringworld` | tsage | Ringworld, Return to Ringworld, Blue Force | 4.0 MB |
| `ScummVM-MADS` | mads | Rex Nebular, Dragonsphere, Return of the Phantom | 4.4 MB |

Games that need more than 320 pixels, 16-bit color or 3D are out: SCI32 (Gabriel Knight, Phantasmagoria, ...), The Feeble Files, I Have No Mouth, Discworld 2, Broken Sword, The Neverhood, Toonstruck, the Humongous games and The Curse of Monkey Island. Rebel Assault, Lands of Lore and Eye of the Beholder aren't included either.

The tests were made in FS-UAE (A1200, 68020 at 14 MHz, 8 MB Fast, Kickstart 3.1) with 40 free games and demos from scummvm.org; the MIDI output through CAMD was not run in the emulator: it was tried by the users of a test build on their Amigas. The results are in the STATUS section of [`README-AGA.txt`](dist-files/README-AGA.txt), which is also the user manual.

The [Converter](converter/README.md) prepares the games on a Windows PC: drop the game's ZIP on it and it finds the game, picks the executable and writes an LHA archive, a standalone LHA with ScummVM included, or an HDF disk for emulators. It also converts the audio tracks and ScummVM Tools audio, extracts the Remastered editions, can set a game up for a MIDI device and tells you when a game can't run.

## Download
Everything is on the Releases page:
- `ScummVM-AGA-2026.4.0.lha`: the whole package with Workbench icons
- `ScummVM-AGA-2026.4.0-ADF.zip`: 5 install floppies (ScummVM and ScummVM-v7)
- `ScummVM-AGA-2026.4.0-<set>-ADF.zip`: add-on floppies for the other executables (Sierra 3, Fantasy 5, Europe 3, Misc 3, 90s 3, Ringworld 3, MADS 3), installed afterwards with the same Install-ScummVM
- `ScummVM-AGA-Converter.exe`: the Converter, a single file

Windows SmartScreen may warn about the Converter because it is new and not code-signed: click "More info" and then "Run anyway".

## Requirements
- AGA chipset (A1200, A4000, CD32 with expansion)
- 68020 or better, no FPU needed. A 68030 or better is recommended: on a 68020 at 14 MHz the games work, but the heavier ones (Day of the Tentacle, Sam & Max, The Black Hole) play slower than intended, and a new room coming up or a scrolling screen is jerky
- 8 MB of Fast RAM
- Kickstart 3.1 and Workbench 3.x, with `mathieeedoubbas`, `mathieeedoubtrans` and `mathieeesingtrans` in `LIBS:`

Full Throttle and The Dig need more than 8 MB: only the Full Throttle demo runs with 8 MB, and on a 14 MHz 68020 its videos are very slow. The Dig demo runs out of memory with 8 MB after the intro. For those two use a 68030 or better with at least 16 MB of Fast RAM; Zorro III RAM works too.

## Building
```bash
./toolchain.sh work    # GCC 16 for m68k-amigaos, taken from the Docker image without running it
./build.sh work        # downloads ScummVM 2026.4.0, applies src/ and patches/, builds everything
```
Output in `work/dist/`: the `ScummVM-AGA/` drawer (engine data in `data/`, sources in `Source/`), the `.lha` and the ADF zips. `TOOLCHAIN=/path/opt/m68k-amigaos` reuses a toolchain already extracted. The nine executables take about 15 minutes on 4 cores.

Most of the code is built with `-Os`; only what runs per pixel, sample or frame gets `-O2` (see `amigaaga.mk`).

The Converter is also built on GitHub by `.github/workflows/build-converter.yml` (Actions tab, artifact `ScummVM-AGA-Converter`).

Releases are published by `.github/workflows/publish-release.yml`: push a branch `release/<name>` based on `main` with a `release-files/` folder containing `release.conf` (`TAG`, `TITLE`, `TARGET`, optionally `DELETE_RELEASES`, `DELETE_BRANCHES` and `DELETE_TAGS`; without `TAG` it only deletes; `MOVE_TAG=true` moves the tag of an existing release to `TARGET`), an optional `release-notes.md` and the files to attach. The branch is deleted afterwards.

The About dialog shows the release number, which `build.sh` takes from the first heading of `CHANGELOG.md` (`## 2026.4.0-aga8 (2026-12-12)`, or `-aga12.5` for a release between two others). While that heading says `(not released yet)` the About says "test build": put the date there before building the release files.

## Layout
- `src/backends/platform/amigaaga/`: OSystem and `main()`, timer, semaphores, dlmalloc, Chip RAM buffers, 68020 `memcpy`/`memset`, profiler, the Kickstart math fix, per-engine music defaults
- `src/backends/graphics/amigaaga/`: AGA screen, dirty tiles, RGB332 overlay, software cursor, c2p in C and 68020 asm, screen copy with tile compare in 68020 asm
- `src/backends/mixer/amigaaga/`: Paula through `audio.device`, refilled by its own process
- `src/backends/events/amigaaga/`, `src/backends/fs/amigaos3/`: input and filesystem
- `src/engines/scumm/smush/codec37m68k.S`: codec37 in 68020 asm
- `src/engines/scumm/amigaaga-costume*`: characters (scaled, at full size, cut by the screen edge) drawn by a column loop in 68020 asm
- `src/engines/scumm/amigaaga-actor-redraw.cpp`: v6 characters redrawn only in the 8 pixel columns where something changed
- `patches/`: changes to the ScummVM core (configure, guards, audio at 11025 Hz, memory and speed tweaks for v6/v7, ...)
- `installer/`: Install-ScummVM, the floppy installer
- `converter/`: the Converter, and the tool that makes the release files
- `tools/`, `test/`: helper scripts and tests (host, vamos and on the Amiga)
- `docs/`: [notes](docs/NOTES.md), [the Kickstart 3.1 math bug](docs/verification.md), [a look at NovaCoder's AGA port](docs/novacoder-port.md)

## Tests
On the host: c2p against a reference, the software IEEE mul/div against the FPU (8 million cases), `memcpy`/`memset` against libc. Under vamos (68020 emulation): the asm c2p, codec37, codec47, costumes (scaled, unscaled, cut by the top or bottom of the screen) and screen copy against the C versions, costume limbs clipped to columns against the same limbs drawn whole; the asm tests were also checked against deliberately broken code. `tools/opcheck.py` checks that the executables contain no FPU, MMU or 040/060 instructions. In FS-UAE: the games listed in README-AGA.txt, the installer from floppies, the Converter's archives and disks started from Workbench.

## Known limitations
- No AdLib/MIDI emulation by default, too heavy for a 68020. Speech, effects, WAV tracks, the Paula music of the Amiga versions (with two exceptions, see MUSIC in README-AGA.txt) and iMuse Digital work. With a MIDI interface and `camd.library` the music of the PC games can go to a Roland MT-32 or a General MIDI module (`music_driver=camd`, see README-AGA.txt).
- No compressed audio: Ogg/MP3/FLAC tracks have to be converted (the Converter or `tools/ogg2wav.sh` do it).
- Full-screen redraws run at 3-4 fps on a 14 MHz 68020, the Full Throttle and Dig videos at about 5 decoded frames per second. Day of the Tentacle, Sam & Max and the fan games on that engine skip the drawing of a frame when the machine is behind (`amiga_frame_skip`).
- The first opening of the ScummVM menu takes about 7 seconds on a 68020 at 14 MHz (theme parsing).
- Apart from the CAMD test build, the tests behind this repository are all under emulation: reports from real hardware are welcome.

## Thanks
- The ScummVM team, for ScummVM itself.
- NovaCoder, whose AGA port of ScummVM 1.6 (on Aminet) showed that it could be done. It was studied for ideas only, no code was taken ([notes](docs/novacoder-port.md)).
- Mikael Kalms, whose chunky-to-planar routines are the reference on the Amiga. The c2p here is written from scratch but uses the same merge technique.
- Stefan "Bebbo" Franke for amiga-gcc and libnix, and the maintainers of the `amigadev/crosstools` image.
- Doug Lea (dlmalloc), Sean Barrett (stb_vorbis), David Reid (dr_mp3, dr_flac), Jean-loup Gailly and Mark Adler (zlib), Haruhiko Okumura (ar002, the LHA compression).
- Everyone in the Amiga community who tested the port and reported bugs.

## License
GPL version 3 or later ([`LICENSE`](LICENSE)), like ScummVM. ScummVM is copyright of its developers; the changes and new files are © 2026 Danny Ghost. [`NOTICE.md`](NOTICE.md) lists the changed ScummVM files, the official sources with their SHA-256 and the third-party licenses. The `.lha` package and the floppies carry the corresponding sources in `Source/`.

Unofficial port, not affiliated with the ScummVM team. Changes are in [`CHANGELOG.md`](CHANGELOG.md).
