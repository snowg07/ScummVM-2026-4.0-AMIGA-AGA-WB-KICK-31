# ScummVM 2026.4.0 for AGA Amigas (AmigaOS 3.x, 68020)

An **unofficial** port of ScummVM 2026.4.0 for the Amiga 1200 and other AGA Amigas. It does not use a graphics card (RTG), SDL or AHI:
- a 256-color Intuition screen with chunky-to-planar (c2p) conversion in 68020 assembly, only for the areas that changed;
- audio straight to Paula through `audio.device`;
- input from IDCMP;
- a filesystem based on dos.library.

Nine executables in the same package, each with a group of ScummVM engines: all together they would not fit in 8 MB of Fast RAM (the common core takes about 2.35 MB in each executable). The list is in [`variants.txt`](variants.txt).

| Executable | Engines | Games | Size |
|---|---|---|---|
| `ScummVM` | SCUMM v0–v6 | from Maniac Mansion to Day of the Tentacle and Sam & Max | 3.7 MB |
| `ScummVM-v7` | SCUMM v0–v7 | plus **Full Throttle** and **The Dig** (SMUSH videos, iMuse Digital) | 3.9 MB |
| `ScummVM-Sierra` | sci, agi, dgds | King's Quest, Space Quest, Leisure Suit Larry, Police Quest, Quest for Glory, Laura Bow, EcoQuest (AGI and SCI up to SCI1.1); Rise of the Dragon, Heart of China, Willy Beamish | 4.1 MB |
| `ScummVM-Fantasy` | kyra, agos, saga, queen | Legend of Kyrandia 1–3, Simon the Sorcerer 1–2, Elvira 1–2, Waxworks, Inherit the Earth, Flight of the Amazon Queen | 4.0 MB |
| `ScummVM-Europe` | gob, parallaction, cine, teenagent, drascula, cruise | Gobliiins 1–3, Ween, Bargon Attack, Future Wars, Operation Stealth, Cruise for a Corpse, Nippon Safes, Teen Agent, Drascula | 4.0 MB |
| `ScummVM-Misc` | sky, lure, dreamweb, chewy, hugo, tucker, voyeur, lab, made, draci, cge, cge2 | Beneath a Steel Sky, Lure of the Temptress, DreamWeb, Chewy, Hugo 1–3, Bud Tucker, Voyeur, Labyrinth of Time, Return to Zork, Dračí Historie, Soltys, Sfinx | 3.8 MB |
| `ScummVM-90s` | sherlock, access, tinsel, illusions | Serrated Scalpel, Amazon: Guardians of Eden, Martian Memorandum, Discworld, Duckman | 3.8 MB |
| `ScummVM-Ringworld` | tsage | Ringworld, Return to Ringworld, Blue Force | 4.0 MB |
| `ScummVM-MADS` | mads | Rex Nebular, Dragonsphere, Return of the Phantom | 4.4 MB |

Excluded because they need more than 320 pixels of width, 16-bit color or 3D: the SCI32 games (Gabriel Knight, Phantasmagoria, King's Quest 7, ...), The Feeble Files, I Have No Mouth, Discworld 2, Broken Sword, The Neverhood, Toonstruck, the Humongous games and The Curse of Monkey Island (v8). Rebel Assault and the role-playing games Lands of Lore and Eye of the Beholder are excluded as well.

Tested in FS-UAE (A1200 68020 at 14 MHz, 8 MB Fast, Kickstart 3.1) with the Converter's HDF disks, 40 free games and demos from scummvm.org: all nine executables start their games; Paula music of the Amiga versions (Simon, Elvira, Future Wars, Operation Stealth, Gobliiins, Queen), PCjr for AGI and SCI, digital speech and sound effects where present. The list with the results is in the STATUS section of README-AGA.txt.

End-user instructions (in English, ISO-8859-1 encoded in the package): [`dist-files/README-AGA.txt`](dist-files/README-AGA.txt).

To prepare the games there is the **Converter** for Windows ([`converter/`](converter/README.md)): given a ZIP with the game, it recognizes the game (about 3300 versions from ScummVM's tables), picks the right executable and creates an LHA archive or an HDF disk for WinUAE with that executable already inside. It also converts audio tracks, ScummVM Tools audio (SCUMM and Flight of the Amazon Queen) and the files of the Remastered editions, and it rejects games that cannot run, stating the reason.

## Download
The ready-made files are on the repository's **Releases** page:
- `ScummVM-AGA-2026.4.0.lha`: the complete package (all executables) with the Workbench icons;
- `ScummVM-AGA-2026.4.0-ADF.zip`: 5 floppy disks of 880 KB with the hard disk installer (ScummVM and ScummVM-v7);
- `ScummVM-AGA-2026.4.0-<group>-ADF.zip`: the additional floppies for each of the other executables (Sierra 3, Fantasy 5, Europe 3, Misc 3, 90s 3, Ringworld 3, MADS 3), to be installed after the base ones with the same Install-ScummVM program;
- `ScummVM-AGA-Converter.exe`: the Converter for Windows (a single file, nothing to install).

## Requirements
- A1200, A4000 or CD32 with the AGA chipset.
- 68020 CPU or higher; no FPU needed.
- **8 MB of Fast RAM.**
- Kickstart 3.1+ and Workbench 3.x, with `mathieeedoubbas`, `mathieeedoubtrans` and `mathieeesingtrans` in `LIBS:`.
- Full Throttle runs even on an A1200 with a 14 MHz 68020 and 8 MB, but with very slow videos. With 8 MB the demo of The Dig stops for lack of memory after the intro video: its music is a single 2.4 MB resource (the full game reads it in pieces from the `.BUN` files; not tested). A 68030 with at least 16 MB is recommended.

## Structure
| Path | Contents |
|---|---|
| `src/backends/platform/amigaaga/` | OSystem, `main()`, timer.device, `SignalSemaphore` mutexes, dlmalloc, "slow" buffers in Chip RAM, `memcpy`/`memset` for the 68020, profiler, math ROM fix; `amigaaga-gamedefaults.cpp`: music device per engine (PCjr, PC speaker, Amiga driver) and 320-pixel SCI graphics |
| `variants.txt` | the executables: build folder, name, floppy set, engines, `data/` files, description |
| `src/backends/graphics/amigaaga/` | AGA screen, dirty tiles with content comparison, RGB332 overlay, software cursor, c2p in C and in 68020 asm |
| `src/backends/mixer/amigaaga/` | Paula via `audio.device` from a separate process (priority 5), double buffer in Chip RAM |
| `src/backends/events/amigaaga/` | keyboard (rawkey and keymap), relative mouse, Ctrl-C |
| `src/backends/fs/amigaos3/` | AmigaOS 3 filesystem: Lock/Examine/ExNext, deadlock-free volume list |
| `src/engines/scumm/smush/` | `codec37m68k.S`: decoder for codec37 videos (modes 3 and 4) in 68020 assembly |
| `patches/` | patches to the ScummVM core: configure, `__amigaos3__` guards, Paula at the output rate, mono and without floating-point filters, hash, splash, mono audio conversion, debug channels; AGI PCjr at 11025 Hz, reduced VGA memory for Simon 2; for v7: Rebel Assault excluded, resource cache, audio buffers, iMuse at 11025 Hz, SMUSH frame skipping and frame copying, codec37/codec47 |
| `installer/` | `install.c`: the floppy installer Install-ScummVM (LHA archive split across the floppies, lh5 decompression, ASL requesters, `Assign ScummVM:` in `S:User-Startup`; the additional floppies install into the `ScummVM:` drawer) |
| `converter/` | Converter for Windows and Linux: prepares the games (ZIP → LHA and HDF disk) and creates the release files (`scummvm-aga-dist`: LHA with icons and ADF floppies) |
| `tools/` | `hunk2raw.py` (hunk → image for REA), `opcheck.py` (68020 opcode check), `profile.py` (profiler, with exec function names), `ogg2wav.sh` (audio tracks) |
| `test/` | host tests (c2p, IEEE single, `memcpy`/`memset`), 68020 tests under vamos (c2p asm), tests on the Amiga (AGA screen, float) |
| `docs/` | REA analysis of NovaCoder's AGA_030 port and REA verification of this port and of the Kickstart |

## Build
```bash
./toolchain.sh work                     # extracts GCC 16 m68k-amigaos from the Docker image (without docker run)
./build.sh work                         # downloads ScummVM 2026.4.0, applies src/ + patches, builds the executables in variants.txt and creates the package
```
The result is in `work/dist/`:
- `ScummVM-AGA/`: the package, with the engine files in `data/` and the sources in `Source/`;
- `ScummVM-AGA-2026.4.0.lha`: the same with the Workbench icons;
- `ScummVM-AGA-2026.4.0-ADF.zip`: 5 floppy disks of 880 KB with the hard disk installer;
- `ScummVM-AGA-2026.4.0-<group>-ADF.zip`: the additional floppies for each of the other executables.

With `JOBS=3` on 4 cores the nine executables take about 15 minutes.

 With `TOOLCHAIN=/path/opt/m68k-amigaos` an already extracted toolchain is used.

**Publishing a release:** push a branch `release/<name>`, based on `main`, with a `release-files/` folder holding `release.conf` (`TAG=`, `TITLE=`, `TARGET=`, optionally `DELETE_BRANCHES=` and `DELETE_TAGS=`; without `TAG` the run only deletes), an optional `release-notes.md` and the files to attach. The workflow `.github/workflows/publish-release.yml` creates the release (or adds and replaces its files), checks `SHA256SUMS.txt`, then deletes the branch.

The build is optimized for size (`-Os`), with `-O2` only on code that runs per pixel, per sample or per frame (list in `src/backends/platform/amigaaga/amigaaga.mk`): this takes the v7 executable from 5.15 down to 3.9 MB.

## Audio, subtitles and Workbench
- **Audio in a separate process.** Previously Paula was refilled only when the main loop called `update()`: in heavy scenes (up to 470 ms without calls) the double buffer ran dry, with 69–75 dropouts in 240 s of The Black Hole.
  - Now a DOS process at priority 5 waits for the `audio.device` signal and mixes the next buffer even while the game is drawing: 0 dropouts in The Black Hole, Full Throttle and The Dig.
  - 2048-sample buffers (186 ms instead of 371): sound latency is halved. Configurable with `audio_buffer_size`; `amiga_audio_task=false` goes back to polling.
  - dlmalloc, the "slow" buffers and the log are protected by `SignalSemaphore`; the process is stopped with an acknowledged command before the mixer shuts down.
  - An unhandled C++ exception (out of memory) goes through `fatalError()`: audio stopped, screen closed, message shown, memory returned. Previously `abort()` left the audio process alive in unloaded code.
- **Deferred video subtitles.** The text of `TRES` chunks is stored and drawn only if the frame is copied (shown or redrawn): skipped frames cost neither the 64 KB copy nor the text drawing.
- **Starting from Workbench.** A project icon with ScummVM as its default tool (or a drawer passed with Shift + double-click) starts the game in its drawer: `--path=<drawer> --auto-detect`.
- **Long paths.** Fixed a filesystem bug: with paths over 23 characters `Lock()` received an already freed string (a temporary destroyed before the call inside the `<proto/dos.h>` macros) and returned the current directory. Games in drawers with a long path could fail to find `DATA/` or `VIDEO/`.

## Optimizations for A1200s with 8 MB (v7)
Measured with the statistical profiler on the official demos of Full Throttle and The Dig:
- **Memory:**
  - `-Os` executable: −1.2 MB;
  - Rebel Assault code excluded: −0.38 MB;
  - resource cache sized to the free memory (`amiga_resource_cache`), instead of 6 MB;
  - SMUSH SAUD buffers allocated only where needed (Full Throttle and the demo of The Dig);
  - iMuse crossfade buffers halved;
  - large audio buffers in Chip RAM, so the video codecs stay in Fast RAM.
- **Speed:**
  - c2p only for the tiles that actually changed;
  - `memcpy`/`memset` for the 68020: the libnix ones always called exec's `CopyMem`, 15% of the time in videos;
  - SMUSH frame skipping:
    - fixes a bug after INSANE seeks;
    - no longer forces display for palette-only changes;
    - shows at least 1 frame in 5;
  - **iMuse Digital at 11025 Hz**, the rate Paula plays at, also in the path used by Full Throttle and the demo of The Dig:
    - 22050 Hz sounds are decimated 2:1 (average of two samples, then a single volume table lookup);
    - ScummVM's mixer no longer has to resample;
    - `dimuse_sample_rate=22050` in `scummvm.ini` restores the original rate;
  - **codec37 in 68020 assembly** (`codec37m68k.S`, modes 3 and 4, with and without FD/FE): it is the video codec of Full Throttle and of the demo of The Dig;
  - **no frame copy** in videos: the frame stays in the codec buffer and is copied only if something draws over it (subtitles, INSANE);
  - codec47 (videos of the full version of The Dig): fills by long instead of by byte, and glyph tables in native (big-endian) order;
  - text compositing over the graphics with ScummVM's m68k routine written for the Atari port (the ones for costumes are no faster than the C code and stay disabled);
  - mixer: a single multiplication per mono sample, and the Paula buffer written by long;
  - debug channel check without table lookups when no channel is active: SCUMM runs it on every read and write of a script variable (about 4% of the time in v6 games).
- **Results** (68020 at 14 MHz, cycle-exact emulation):
  - Full Throttle demo (10 fps nominal): from about 3.8 to 5.4 decoded frames per second;
  - The Dig demo (15 fps nominal): 5.4 frames per second with the video audio; previously 4.6, but the videos were silent because of a bug;
  - The Black Hole (v6): ScummVM audio conversion down from 6.5% to 3% of the time, and the debug channel check almost free (it was about 4.6%).

## Tests
- `test/run_c2p_test.sh`: C c2p compared pixel by pixel with a reference (on the host).
- `test/run_sfmath_test.sh`: software IEEE single multiplication and division, bit for bit against the host FPU (8 million cases).
- `test/string_test.cpp`: `memcpy`/`memmove`/`memset` against libc (200,000 random cases).
- `test/c2p_asm_test.cpp`: 68020 asm c2p against C c2p, run in 68020 emulation with `vamos` (amitools).
- `test/codec37_asm_test.cpp`: asm codec37 against the C code (proc3 and proc4, with and without FD/FE, random streams with all block types), under `vamos`.
- `test/run_codec47_test.sh` (`codec47_test.cpp`): Amiga codec47 against the original one, both compiled, on synthetic streams and on the `.san` files of the full Dig if available, under `vamos`.
- Every asm test was also checked with deliberate mutations of the code, which the test must detect.
- **Full emulation:** FS-UAE with an A1200 (68020 at 14 MHz, AGA, 8 MB Fast), Kickstart 3.1 and Workbench 3.1 supplied by the user (not included).
  - `ScummVM`: launcher, game menu (Ctrl+F5), a complete SCUMM v6 game.
  - `ScummVM-v7`: official demos of Full Throttle and The Dig (videos, motorcycle sequence) and the same v6 game.
- `tools/opcheck.py`: no FPU, MMU or 040/060 instructions in the executable code.
- `test/make_tres_san.py` and `test/make_nut_font.py`: a video with synthetic subtitles and a test NUT font, for the deferred subtitles (demo of The Dig, which has no font).
- Installer: under `vamos` (decompression bit for bit identical to lhasa, CRC, damaged archive detected, `S:User-Startup` updated with a backup copy) and in FS-UAE from Workbench 3.1 with the 5 floppies in DF1.
- Audio: A/B side by side under the same load, new version against the previous one: same video speed, 0 underruns against 10.

## Known limitations
- No emulated AdLib/MIDI music by default: too heavy for a 68020. Speech, sound effects, WAV tracks, the Paula music of the Amiga versions and iMuse Digital remain.
- No compressed audio (Vorbis, MP3, FLAC): the tracks must be converted with `tools/ogg2wav.sh`.
- Scenes that redraw the whole screen run at 3-4 fps on a 68020 at 14 MHz.
- Full Throttle and The Dig videos on a 68020 at 14 MHz: about 5 decoded frames per second out of 10-15 and about 1 shown per second; audio still takes about a quarter of the CPU.
- Opening the ScummVM menu for the first time takes about 25 seconds, because of parsing the GUI theme.
- Demo of The Dig with 8 MB: it stops for lack of memory after the intro video, in the previous version too. iMuse loads the demo's music in full (a 2.4 MB `SOUN` resource in `DIG.LA1`); the full game streams the `.BUN` files.
- Testing on real hardware has not been done yet.

## License
GNU General Public License version 3 or later (text in [`LICENSE`](LICENSE)), like ScummVM, from which the port is derived. ScummVM is copyright of its developers. The changes and new files are © 2026 Danny Ghost.

[`NOTICE.md`](NOTICE.md) lists:
- the changes to the ScummVM 2026.4.0 files;
- the official sources to use, with their SHA-256;
- the licenses of the third-party components.

Unofficial port, not affiliated with the ScummVM team. The `.lha` package and the floppies include the corresponding sources (`Source/`).

The work log is in `STATUS.md`, the plan in `PLAN.md`.
