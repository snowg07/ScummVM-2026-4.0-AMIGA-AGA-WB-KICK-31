# ScummVM-AGA Converter

Prepares adventure games for ScummVM-AGA on the Amiga: LucasArts (SCUMM), Sierra (AGI, SCI), Westwood, Adventure Soft, Revolution, Coktel, Delphine and the other engines of the port. Windows program with a window; on Linux it builds as a command line tool.

Drop the ZIP with the game (data files, audio, everything) on the window and you get:
- `<game>.lha`: the game drawer with a "Play" icon, to unpack on the Amiga. "Play" starts `ScummVM:<executable>`, so it needs ScummVM-AGA installed with that executable and the `ScummVM:` assign (the floppy installer adds it to `S:User-Startup`).
- `<game>.hdf`: a hard disk image for WinUAE or Amiga Forever with the game and the one ScummVM executable it needs (plus its `data/` files). Mount it as a second drive and double-click "Play".
- `<game>-standalone.lha` (optional): for giving a game to someone with a real Amiga. It unpacks to the game drawer with "Play" and a `ScummVM` drawer inside holding the executable, its data files, `saves/` and the docs. Nothing to install: "Play" points to `ScummVM/<executable>` relative to the game drawer, and settings and saves stay in that drawer. Each archive carries its own ScummVM, about 2 MB packed.

## What it does
- Input: a ZIP (zip64 and over 4 GB included) or a folder. The game can be in a subfolder.
- SCUMM games are found by their index file (`*.000`, `*.la0`, `*.sm0`, `00.lfl`, `000.lfl`, `disk01.lec`, `*.d64`) and go to `ScummVM` or, for Full Throttle and The Dig, `ScummVM-v7`.
- Everything else is matched against ScummVM 2026.4.0's own detection tables (`src/gamedb.inc`, made by `tools/gen_gamedb.py`): about 3300 versions for 36 engines, by file name and size. An unknown version is recognized from the engine's usual file names, with a warning.
- Games that can't run are refused with the reason: The Curse of Monkey Island, Humongous games, SCI32, 640x480 or 16-bit games, engines not in the port, compressed SAN videos and BUN files.
- Copying keeps subfolders (`DATA/`, `VIDEO/`, ...), skips installers and the DOSBox/ScummVM of the digital editions, cuts names to 30 characters (the game drawer to 25, so its `.info` fits) and replaces characters AmigaDOS doesn't accept. DOS/Windows executables are kept only for engines that read them (TROLL.EXE, Cruise for a Corpse's `.OVL`, ...).
- `.ogg`/`.mp3`/`.flac`/`.wav` tracks become 8-bit mono WAV at 11025 Hz, what Paula plays without decoding (stb_vorbis, dr_mp3, dr_flac, filtered resampling).
- "Audio 22050 Hz" (`--audio-22050`, off by default) converts tracks and SCUMM speech at 22050 Hz instead, for a 68030 or better: clearer sound, twice the size. The "Play" icon then gets the tool type `OUTPUT_RATE=22050`, so ScummVM-AGA plays that game at 22050 Hz (needs ScummVM-AGA 2026.4.0-aga5 or later; older versions play it at 11025 Hz).
- "MIDI device through CAMD" (`--camd`, or `--camd-mt32` for a Roland MT-32 or an mt32-pi in MT-32 mode; off by default) gives the "Play" icon the tool types `MUSIC_DRIVER=camd` and `NATIVE_MT32=false` (`NATIVE_MT32=true` with `--camd-mt32` or the MT-32 box): ScummVM-AGA then plays that game's music on a MIDI device through CAMD. The Amiga needs `camd.library` and a MIDI interface. Needs ScummVM-AGA 2026.4.0-aga7 or later; older versions ignore these tool types.
- ScummVM Tools audio for SCUMM (`monster.so3`, `.sog`, `.sof`) is turned back into the original uncompressed `MONSTER.SOU`.
- Flight of the Amazon Queen CD with a compressed `queen.1c` (the freeware versions from scummvm.org) gets its speech rebuilt as on the CD, 8 bit 11840 Hz. The Italian version is 6745 clips, from 98 to 191 MB, in about 15 seconds.
- Other ScummVM Tools audio (`.cmp`, `.vog`, Simon/Kyrandia/ITE/Tucker/Discworld tracks, compressed SCI `resource.aud`, ...) is skipped with a warning asking for the original files.
- Remastered editions (Day of the Tentacle, Monkey Island 1 and 2 SE, Full Throttle Remastered): the classic game is pulled out of `tenta.cle`, `monkey1.pak`, `monkey2.pak` or `full.data`, also from inside the ZIP.
- LHA with lh5 and headers LhA on the Amiga understands. HDF with FFS (`DOS\1`), no RDB, the geometry WinUAE uses for plain HDF files, 10% free (at least 2 MB) for saves; not bootable, since Kickstart and Workbench can't be distributed. Workbench icons are written by the program itself.
- The HDF and the standalone LHA include `Sources.txt` with the license and where the sources are.

## Usage
On Windows just run `ScummVM-AGA-Converter.exe`: drag the ZIP into the window (or onto the exe, or use "Browse..."), pick the output folder and the formats (standalone is off by default) and press "Convert". Leave "Audio 22050 Hz" off for a 68020.

Windows SmartScreen may warn about the exe the first time, because it is new and not code-signed: click "More info" and then "Run anyway". The program is built from the sources in this repository (see Building).

Command line, Windows or Linux:
```
ScummVM-AGA-Converter.exe <game.zip|folder> <output folder> [--name NAME] [--no-lha] [--no-hdf] [--standalone] [--audio-22050] [--camd|--camd-mt32]
scummvm-aga-conv             <game.zip|folder> <output folder> [--name NAME] [--no-lha] [--no-hdf] [--standalone] [--audio-22050] [--camd|--camd-mt32]
scummvm-aga-conv             <game.zip|folder> --detect
```
`--detect` only prints the engine, executable and folder of the game it found.

## Building
```bash
./build.sh <ScummVM-AGA folder> [output folder]
```
The ScummVM-AGA folder is the package made by `../build.sh` (`work/dist/ScummVM-AGA`); it gets embedded in the program for the HDF and standalone outputs. Needs g++, `x86_64-w64-mingw32-g++` and zlib for both (`zlib1g-dev`, `libz-mingw-w64-dev`). Produces `ScummVM-AGA-Converter.exe` (static) and `scummvm-aga-conv`.

The `Build Converter` workflow (`.github/workflows/build-converter.yml`) does the same on a clean GitHub runner, Amiga executables included, and keeps the exe as the run's artifact. It runs on every push to `main` that touches the code, or by hand from the Actions tab.

`src/dist.cpp` builds `scummvm-aga-dist`, used by `../build.sh` to make the release LHA and the install floppies.

## Sources
- `src/source.*`: ZIP (zlib, zip64, streaming) and folders
- `src/convert.*`: detection and the conversion itself
- `src/games.*`, `src/gamedb.inc`: game table for the non-SCUMM engines
- `src/audio.*`: decoding, resampling, 8-bit WAV
- `src/sou.*`, `src/rebuild.*`: `MONSTER.SOU` and `queen.1c`
- `src/kapl.*`: Remastered containers
- `src/lha.*`, `src/ffs.*`, `src/icon.*`: LHA archives, FFS images (HDF and ADF), Workbench icons
- `win32/`: the Windows window, resources, icon, manifest
- `third_party/`: stb_vorbis (public domain / MIT), dr_mp3 and dr_flac (public domain / MIT-0)

## Testing
Done with the Linux build. LHA output extracted with `lha` and lhasa, HDF and ADF images checked with `xdftool`. Tracks made with ffmpeg, flac and lame. `MONSTER.SOU` rebuilt from the Full Throttle demo compressed with `scummvm-tools`: same offsets and tags, audio correlation 0.978. Remastered containers tested with synthetic files (`test/make_kapl.py`). Detection checked on 38 freeware games and demos for 30 engines, each one confirmed with the chosen executable's `--detect` under vamos; refusals checked with fake folders shaped like Gabriel Knight, The Feeble Files, Adibou 2 and Discworld 2. In FS-UAE: HDF disks of 40 games, the Italian Amazon Queen CD with rebuilt speech, Drascula with its audio pack, and standalone archives started from Workbench.

The Windows window builds but hasn't been run here (no working Wine); the conversion code is the same as the Linux build.

## License
GPL v3 or later, since the program contains the ScummVM-AGA executables. The libraries in `third_party/` keep their own licenses, included in the files.
