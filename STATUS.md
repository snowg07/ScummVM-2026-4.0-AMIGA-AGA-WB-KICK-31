# Work status: resume from here

## Progress (2026-11-27, English interface)
- The Converter (window, command line, messages, version information), the floppy installer and the backend's out-of-memory message are in English.
- English names on the Amiga side:
  - the installer is "Install-ScummVM" (not "Install": Workbench already has `C:Install`, which writes boot blocks); its `Install-ScummVM.cfg` uses the keys `version`, `disks`, `volume`, `archive`, `drawer`, `bytes`, `addon`, `name`;
  - the game launcher icon made by the Converter is "Play";
  - the sources drawer in the package is `Source/`, the floppy images are `ScummVM-AGA-<version>[-<set>]-diskN.adf`;
  - three add-on sets renamed: `ScummVM-Europe`, `ScummVM-Misc`, `ScummVM-90s`.
- Repository: `converter/`, `installer/install.c`, `variants.txt`, `STATUS.md`, `PLAN.md`, `docs/REA-VERIFICATION.md`.
- **Converter fix (after release aga1):** a game name of 26 characters made the drawer icon `<name>.info` 31 characters long; the HDF writer shortened it to 30, so the icon pointed to a drawer that does not exist ("This drawer cannot be opened" on Workbench). The game drawer name is now at most 25 characters.
- **Standalone LHA in the Converter** (`--standalone`, a third check box in the window): `<game>-standalone.lha` with the game drawer, the "Play" icon and a `ScummVM` drawer inside it with the game's executable, its `data/` files, `saves/`, the documents and `Sources.txt`. "Play" has the relative default tool `ScummVM/<executable>`: Workbench 3.1 (ROM workbench.library) resolves it from the project's drawer. Tested in FS-UAE with the user's Workbench 3.1, the game unpacked into `SYS:WBStartup` (opened at startup like a double-click): Beneath a Steel Sky (with `data/sky.cpt`), The Black Hole and King's Quest IV start, and `scummvm.ini` is written in the game's `ScummVM` drawer. The HDF now also carries `Sources.txt`.

## Progress (2026-11-27, stutter-free audio, Converter, floppy disks)
- **Audio in a separate process** (`backends/mixer/amigaaga/amigaaga-mixer.cpp`):
  - a DOS process "ScummVM audio" (priority 5, 32 KB stack) that waits for the `audio.device` signal and calls `refill()`; Suspend/Resume/Quit commands with acknowledgement; if the process fails to start, polling is still used;
  - 2048-sample buffer (`audio_buffer_size`, previously 4096), `amiga_audio_task=false` selects the old method;
  - dlmalloc with `USE_LOCKS 2` (lock = `SignalSemaphore`), the list of "slow" buffers protected by a semaphore, the log written only by the main task;
  - **results:** 0 underruns in The Black Hole, FT and Dig (previously 69–75 in 240 s with The Black Hole). Parallel A/B test under the same load (2 new + 2 old): FT movie 174/181 s versus 183/171 s, so the same speed; underruns 0 versus 10.
- **Stalls of a few seconds in emulation:** the watchdog (test build, since removed) showed the main task stuck on `SIGF_DOS` (DOS packet) during heavy host I/O; the previous release has the same stalls at the same moments (3.3–3.7 s). They are caused by the emulated disk (a host folder), not by the code.
- **Stall hunt (`fsuae/hunt.sh`, outside the repository):** using FS-UAE's `console_debugger`, if the log stops for 40 s the script enters the debugger (`Tt`: tasks and SP, `r`, stack dumps) and leaves the emulator open. Result (6 rounds planned; 2 real stalls in the second round, in two emulators within the same second, while a fifth emulator was starting):
  - main task stuck inside dos.library: `Seek()` on `FT.000` in one case, `Open()` of the log in the other (stack mapped to symbols);
  - `SigWait` 0x100 (`SIGF_DOS`), signal not received, process port empty: the reply never arrived, nobody "stole" it;
  - DH0 handler with no packets queued, waiting for signal 0x2000 (completion from FS-UAE's host side); resumed with `g`, it stays stuck.
  - Conclusion: FS-UAE loses the completion of a packet of the "host folder" filesystem under heavy host load. It does not depend on ScummVM, and on a real Amiga (or with an HDF) this code path does not exist. For long tests an HDF is preferable to a folder.
- **Unhandled C++ exceptions** (in practice `std::bad_alloc`; ScummVM is compiled with `-fno-exceptions`, but libstdc++'s `operator new` throws anyway): the default `abort()` skipped the exit list and left the audio process running in unloaded code, the screen open and about 6 MB lost. Now `std::set_terminate()` goes through `fatalError()`: audio stopped, screen closed, an "out of memory" requester, `exit()`. Verified: after exiting, `avail` shows 135 KB in use out of 8 MB.
- **The Dig demo with 8 MB:** after the opening movie it requests 2.4 MB of contiguous memory with about 770 KB free and stops, with the previous release as well. Backtrace (logged with `--debuglevel=1` when an allocation over 1 MB fails): `IMuseDigital::diMUSEProcessStreams` → `waveQueryStream` → `loadResource(rtSound)` → `readSoundResource` → `createResource`: the demo's music is a single 2.4 MB `SOUN` resource in `DIG.LA1`, loaded in full. The full game reads music and voices from the `.BUN` files in blocks (a different code path). Possible solution: read these resources in chunks too in iMuse's "early" path.
- **Deferred SMUSH subtitles:** `handleTextResource` stores the text (`_deferredTexts`) if the frame is still in the codec buffer; `ensureDst()` draws it after the copy; texts for skipped frames are discarded. Test: `test/make_tres_san.py` (synthetic `TRES` chunks in The Dig demo) and `test/make_nut_font.py` (5×7 NUT font: the demo has no fonts, and those of the FT DOS demo are in an older format that ScummVM does not load).
- **Starting from Workbench:** with a project icon (default tool ScummVM) or a drawer passed with Shift + double-click: `--path=<drawer> --auto-detect`. Tested in FS-UAE with WB 3.1: HDF disk made by the Converter, "Play" icon, the FT demo starts.
- **Long-path bug (AmigaOS 3 filesystem), found while testing Workbench startup:** `Lock((CONST_STRPTR)lockablePath(_path).c_str(), ...)` passed the `c_str()` of a temporary `String`. The `<proto/dos.h>` macros (`LP2`) copy the argument into a local variable of a statement expression, so the temporary was destroyed before the call into dos.library.
  - Up to 23 characters the string is stored inside the object and survives by chance; beyond that it lives on the heap, already freed: dlmalloc writes its pointers there (first byte 0) and `Lock()` receives an empty name, so it returns the current directory.
  - Symptoms: with games in drawers with long paths (for example `Full Throttle demo:Full Throttle demo`), listing `DATA/` or `VIDEO/` returned the root of the disk, hence "Game data not found" or `icons.nut` not found, at random.
  - Fixed with named local variables (4 places in `amigaos3-fs.cpp`); verified on an FFS HDF and on a host folder, from Shell and from Workbench.
- **Starting from Workbench with a drawer:** the last argument is used (the other selected icons, such as a disk, come first); a drawer passed as parent + name is resolved. Verified with Shift + double-click.
- **Diagnostics:** with `--debuglevel`, a failed allocation over 1 MB writes the return addresses to the log.
- **Regression tests:** `codec37_asm_test` OK, `run_codec47_test.sh` OK (50 frames).
- **Converter** (`converter/`, portable C++17 + Win32):
  - ZIP (including zip64) or folder; recognizes the game from the index file, flags COMI, Humongous, and compressed SAN and BUN files;
  - ogg/mp3/flac tracks → 8-bit mono WAV at 11025 Hz (stb_vorbis, dr_mp3, dr_flac, resampling with a Blackman window);
  - ScummVM Tools' `monster.so3/.sog/.sof` → original `MONSTER.SOU` (8-bit VOC at the original offsets);
  - Remastered editions (KAPL containers of DOTT, MI1/MI2 SE, FT): streaming extraction of the classic files;
  - output: LHA archive (our own lh5 implementation, Amiga level-1 headers) and an FFS HDF disk without RDB with ScummVM included; `.info` icons written by our own code;
  - FFS: file data can now be split around the root block (needed for floppy disks);
  - Win32 window with drag and drop, folder selection, LHA/HDF checkboxes, progress bar, log, conversion in a separate thread; with two arguments it works from the command line;
  - static `ScummVM-AGA-Converter.exe` (mingw-w64), 5.3 MB with ScummVM-AGA included; imports only system DLLs (Vista or later).
  - Wine does not run in the build environment (the loader crashes before loading any program): the window has not been tested, only compiled; the core is the same one tested on Linux.
- **Installation floppy disks** (`installer/install.c`, `converter/src/dist.cpp`):
  - `build.sh` creates `ScummVM-AGA-2026.4.0.lha` with the icons and 5 ADFs (volumes `ScummVM-AGA-1`…`5`); the `ScummVM-AGA.lha.N` files joined together form the LHA archive;
  - "Install-ScummVM" (15 KB, libnix): ASL requester for the drawer, streaming read of the parts (AmigaDOS asks for the next disk by itself), lh5 decompression with CRC, file dates, `Assign ScummVM:` in `S:User-Startup` with a backup copy;
  - verified: ADFs valid according to `xdftool`; installation under vamos bit-identical to extraction with lhasa; damaged disk detected (CRC); `S:User-Startup` updated without touching the rest; in FS-UAE with Workbench 3.1, the 5 disks in DF1 with disk swapping: 79 files installed, identical to the archive.

## Progress (2026-11-27, faster movies)
- **iMuse audio at 11025 Hz in the "early" path too** (Full Throttle and The Dig demo), as requested:
  - "any rate" dispatch (`dispatchProcessDispatchesAnyRate`): counts in output frames, conversion for each source block;
  - mixer: 2:1 decimation of 22050 Hz sounds (average of the two bytes, then a single lookup in the linear volume table);
  - SMUSH: SAUD data stays at 22050 Hz, voice ducking with the original timing;
  - default `dimuse_sample_rate=11025` on the Amiga, `22050` to return to the original;
  - verification: dump of Paula's output (test build) at 22050 and at 11025 Hz, identical spectra up to 3.2 kHz and the same duration (215 s), so pitch and timing are correct.
- **Bug fixed:** The Dig demo's movies were silent (SAUD buffers allocated only for `GID_FT`); `isFTSoundEngine()` is now used.
- **Codec37 in 68020 assembly** (`src/engines/scumm/smush/codec37m68k.S`), modes 3 and 4 with and without FD/FE:
  - the FT demo uses mode 3, The Dig demo mode 4 (The Dig demo also uses codec37, not codec47);
  - verified bit for bit: `test/codec37_asm_test.cpp` under vamos (52 random cases; deliberate mutations are detected) and, in the game, a C/asm comparison over 200 real frames.
- **"Lazy" frame copy:** the frame stays in the codec buffer (`_frameSrc`, `ensureDst()`) and is copied only if something draws over it. About +10% decoded frames.
- **Codec47** (full The Dig): long-word fills, glyph tables in native order; verified with `test/run_codec47_test.sh` (two builds of the same file, synthetic streams; the full game's `.san` files are not available).
- **m68k routines from the Atari port:** enabled `USE_M68K_GFX_ASM` (text compositing, from 3.3% to 2.3%).
  - `USE_M68K_COSTUME_ASM` tried and left disabled: with The Black Hole, costumes cost 6.1% both in C (-O2) and in asm.
  - In hunk object files the assembler's local constants became conflicting global symbols: `ASFLAGS += -Wa,--strip-local-absolute`.
- **Debug channels** (`common/debug.cpp`): `isDebugChannelEnabled()` returns immediately if no channel has ever been enabled. SCUMM calls it on every `readVar`/`writeVar`, and it cost about 4.6% in v6 games (two lookups in a HashMap).
- **Mixer:** mono conversion with one 16×16 multiplication per sample instead of two 32-bit ones; Paula buffer written in long words.
- **Measurements** (FS-UAE cycle-exact, A1200 68020 at 14 MHz, 8 MB, KS 3.1 + WB 3.1):
  - FT demo (`DEMO-PTA.SAN`, 909 frames, 10 fps nominal): from about 3.8 to 5.4 fps decoded (909 frames in 169.7 s); the 11025 Hz audio alone gives +1%, the lazy copy about +15%, the rest comes from the asm;
  - The Dig demo (`DEMOFRNT.SAN`, 985 frames, 15 fps nominal, codec37 mode 4): 5.4 fps with audio (985 frames in 181.9 s); 4.5 with the codec in C, 4.6 before but without audio;
  - note: with several emulators and builds running in parallel, the I/O of the emulated disk (a host directory) slows down a little in emulated time; comparisons are made under the same load.
  - The Black Hole (v6): audio conversion from 6.5% to 3%; audio underruns over the same emulated time are the same as in the previous version (69 versus 75 at 240 s, in scenes with heavy redrawing).
  - Underruns also depend on the I/O of the emulated disk, which varies in emulated time with the host load: they must be compared over the same interval and with no other processes running.
  - `opcheck` clean for both executables.
  - Current FT profile: codec37 asm 14%, iMuse mixer 9%, c2p 7%, `memcpy` 7%, `copyRectToScreen` 7%, ScummVM audio conversion 6%, Paula buffer 5%.
- **`tools/opcheck.py`:** also recognizes tables of code pointers (including inside tables of structs, as in `Graphics::getFastBlitFunc()`), which gave two false positives in the new build; the test with an executable compiled for FPU still flags the real FPU instructions.
- **Package:** `dist/ScummVM-AGA-2026.4.0.lha` regenerated from scratch with `build.sh` (SHA-256 `984a63a4…21ef49`, 3.9 MB) and tested in emulation: FT demo 909 frames in 171.1 s, The Dig demo 985 frames in 181.3 s, The Black Hole with `ScummVM` (actors and text correct).
- **Possible next steps:**
  - movie subtitles drawn only on the frames that are displayed (currently they force the frame copy);
  - a longer audio buffer for v6 scenes with heavy redrawing (updates of up to 470 ms, the buffer is 370 ms);
  - codec47 in asm, once the full Dig's `.san` files are available to verify it;
  - testing on real hardware.

## Progress (2026-11-27, Full Throttle and The Dig)
- **New executable `ScummVM-v7`** (SCUMM v0–v7) alongside `ScummVM` (v0–v6). `build.sh` builds both and puts the sources in `Source/` in the `.lha` (GPL).
- **Memory for an A1200 with 8 MB:**
  - `-Os` with a list of hot files at `-O2`: v7 from 5.15 to 3.94 MB;
  - Rebel Assault excluded (`DISABLE_SCUMM_REBEL`): −0.38 MB;
  - v7 resource cache = a quarter of free memory (`amiga_resource_cache`);
  - SAUD buffers only for FT;
  - iMuse crossfades halved;
  - large audio buffers in Chip RAM (`amigaSlowAlloc`).
  - Without these changes FT ran into `std::bad_alloc`.
- **Speed:**
  - differential c2p (tiles compared during the copy);
  - `memcpy`/`memset` for the 68020: libnix used `CopyMem`, 15% in movies;
  - SMUSH frame skipping fixed and reworked;
  - exec function names in the profiler (`--lvo`).
- **Measurements** (FS-UAE cycle-exact, A1200 68020 at 14 MHz, 8 MB, KS 3.1 + WB 3.1):
  - FT demo: movie decoded at about 4–4.5 fps out of 10, about 1 fps displayed, few underruns; memory stable (about 0.7 MB Fast and 0.46 MB Chip free);
  - The Dig demo: about 4.6 fps out of 12; memory stable;
  - v6 game OK with `ScummVM-v7` too.
  - Movie profile on the 020: codec37 23%, 22 kHz iMuse audio + mixer about 27%, frame copy 10%.
  - 030/50: in the CPU's "fast" mode the movie runs at full speed (10 fps, no skipping); FS-UAE's cycle-exact measurement of the 030 is not reliable.
- **Possible next steps:**
  - iMuse at 11025 Hz in the "early" path of FT and the Dig demo too: about −13% CPU;
  - codec37/47 in 68020 asm;
  - avoid the frame copy in the codec.

## Delivery (2026-11-27)
- **Package:** `dist/ScummVM-AGA-2026.4.0.lha` (2.4 MB, SHA-256 `e2c683fc…d2d8`), generated by `build.sh` from scratch (official zip, overlay and patches).
  - The package was verified in emulation with the game.
- **Checks:**
  - `tools/opcheck.py` is clean;
  - REA/Ghidra confirms that the 4 false positives are data (`docs/REA-VERIFICATION.md`).
- **Tested in FS-UAE** (KS 3.1 + WB 3.1, A1200 68020 at 14 MHz, 8 MB Fast):
  - launcher;
  - the in-game ScummVM menu (Ctrl+F5);
  - keyboard and mouse clicks;
  - a SCUMM v6 game with WAV tracks.
- **To do:**
  - testing on real hardware;
  - possibly optimizing the parsing of the GUI theme (the first opening of the menu takes about 25 s);
  - external MIDI via camd (optional);
  - Workbench icon.

## Progress (2026-11-27)
- **First game running in emulation on genuine Kickstart 3.1 + Workbench 3.1** (A1200, 68020 at 14 MHz, AGA, 8 MB Fast).
  - The "reference DOTT" provided for testing is actually *The Black Hole – Oltre l'orizzonte degli eventi*, an Italian game on the SCUMM v6 engine.
  - Working: ScummVM logo (RGB332 overlay), title screen, intro scenes with text and 256-color sprites.
- **Kickstart 3.1 bug found by analyzing the ROM.** In `mathieeesingbas.library` V40 the vector table for systems without an FPU makes `IEEESPMul`/`IEEESPDiv` point inside the table itself, causing guru 8000000B (line-F) on an A1200 without an FPU.
  - Fix: `amigaaga-mathfix` with software IEEE-754 routines, verified bit for bit on 8 million cases (`test/run_sfmath_test.sh`), installed with SetFunction and restored on exit.
- **Startup:**
  - the splash screen no longer instantiates the GUI (patch to `engines/engine.cpp`, `GuiManager::hasInstance()`);
  - first frame at about 7.5 s.
- **Graphics:**
  - a 32×8 grid of dirty tiles instead of the list of rectangles; it never overflows;
  - c2p in 68020 assembly (`amigaaga-c2p-020.S`, verified under vamos with `test/c2p_asm_test.cpp`);
  - direct conversion from the game buffer: a full frame costs about 105 ms of c2p and 5 ms of compose (previously 155 + 21).
- **Audio:**
  - 4096-sample buffer (about 370 ms) and audio polling during c2p: underruns down from 57 to 6 (the remaining ones occur only during loading);
  - nominal rate passed to the mixer to avoid resampling.
- **Profiler:** the frame check on KS 3.1 is stricter (even PC, user-mode SR).

## Progress (2026-11-26, night)
- **Game startup from 105 s to 3.6 s.** Causes found with the statistical profiler (`amigaaga-profiler`, `--debuglevel=4`, `tools/profile.py`):
  1. BDF font scaling in software floating point → `gui_disable_fixed_font_scaling` by default;
  2. libnix's malloc on top of exec's `Allocate()` (54% of the time) → **dlmalloc** with `AllocMem` segments, freed on exit;
  3. GUI theme loaded when the engine is created → `-DDISABLE_HELP` (menu created only when needed), plus `hashit_lower` without `tolower()`.
- **Screen:**
  - drawing goes directly into the screen's real bitmap (AROS ignores `SA_BitMap`);
  - `ScreenToFront` on the first frame;
  - `SetChipRev(SETCHIPREV_BEST)` if SetPatch is missing.
- **Verified with genuine Kickstart 3.1:** correct 256-color AGA screen (`test/agatest.cpp`), with our c2p.
- **Limitations found:**
  - the AROS ROM does not display AGA screens with more than 5 planes;
  - the AROS `mathieee` libraries do not work on KS 3.1.
  - The Workbench 3.x ones are needed in `LIBS:`: a standard requirement, which NovaCoder's port also had.
- **CD audio tracks:** `tools/ogg2wav.sh` (ffmpeg) converts `trackNN.ogg` to `trackNN.wav`, which are read without a decoder.
- **Next:**
  - testing DOTT on KS 3.1 + Workbench 3.1;
  - SCUMM init (about 21 s);
  - performance;
  - package.

## Progress (2026-11-26)
- **Done:**
  - REA analysis of the NovaCoder port → `docs/RE-ScummVM_AGA_030.md`, with `tools/hunk2raw.py`;
  - core and configure patches → `patches/`;
  - complete `amigaaga` backend → `src/`: AGA screen + C c2p, RGB332 overlay, software cursor, IDCMP input, Paula audio.device, timer.device, OS3 filesystem;
  - c2p verified on the host (`test/run_c2p_test.sh`).
- **Build:**
  - 4.85 MB hunk executable after stripping (code 4.43 MB), no hunks forced into Chip RAM; NovaCoder's port takes 9.86 MB in memory;
  - reproducible scripts `toolchain.sh` and `build.sh`.
- **Tests with vamos (68020):**
  - `--version` → "ScummVM 2026.4.0";
  - `--list-engines` → `scumm`;
  - `--detect` on the DOTT data provided for testing → `scumm:tentacle`, path `Games:dott-user/`.
- **Next:**
  - graphics, audio and input tests in FS-UAE (A1200, 8 MB Fast);
  - c2p in assembly and double buffering;
  - opcode check with REA;
  - `.lha` package.


Work paused on request on 2026-11-20. The approved plan is in `PLAN.md`.

## Done
- Chosen version: ScummVM **2026.4.0** (`https://downloads.scummvm.org/frs/scummvm/2026.4.0/scummvm-2026.4.0.zip`).
- Agreed target: A1200 with a 68EC020 at 14 MHz, AGA, OS 3.1+ and **8 MB of Fast RAM**. 8 MB is also the maximum an 020 can address with a trapdoor expansion (24-bit bus).
- Target game: **Day of the Tentacle**, hence a build with only the SCUMM v0–v6 engine.
- Toolchain: the `amigadev/crosstools:m68k-amigaos` image, with GCC 16.2.1, NDK 3.2, libnix/clib2, amitools.
  - It is extracted without running containers (`docker pull` → `docker save` → `tar`); the binaries run directly on Ubuntu 24.04.
  - The daemon must be started first with `dockerd &`.
- amitools (vamos, hunktool) is installed in a virtualenv: `python3 -m venv venv && venv/bin/pip install amitools`.
- DOTT data provided for testing (`TENTACLE.000` of 3417 bytes, `TENTACLE.001` of 5.5 MB):
  - valid SCUMM v6 index, 44 rooms;
  - the MD5 `8f1e6b981a097629bcd78ac4a8e76aa0` is not in ScummVM's table;
  - **must not be committed**: they have to be provided again in the next working session.
- Official demo for comparison: `https://downloads.scummvm.org/frs/demos/scumm/dott-dos-ni-demo-en.zip`.
- Reference for the REA analysis: `https://aminet.net/game/misc/ScummVM_AGA_030.lha` (NovaCoder, ScummVM 1.6.0, 68020+).
  - REA accepts m68k only as `raw-binary`, so `tools/hunk2raw.py` is needed, still to be written.

## Corrections from the project review (to be applied)
1. **Paula filter.** `audio/mods/paula.cpp:124-155` uses floats for every sample: too heavy with soft-float. In `audio/mods/paula.h:56` use `kFilterModeNone` on m68k without an FPU.
2. **Starting from Workbench.** libnix passes `argc=0, argv=WBenchMsg`, while `base/commandLine.cpp:646` reads `argv[0]`. `main()` must build a fake argv.
3. **`KEYCODE_LESS` conflict.** It is also defined by NDK 3.2: extend the guard in `common/keyboard.h:27` with `__amigaos3__`.
   - Include `proto/*` (macros `Read`, `Lock`, `Wait`…) only in the backend's `.cpp` files, after the ScummVM headers.
4. **Other `__amigaos3__` guards:**
   - `common/path.cpp:1243` (`DH0:` paths);
   - `base/version.cpp:58` (`$VER:` cookie);
   - `backends/midi/camd.cpp` and `base/plugins.cpp:127`, for optional external MIDI.
5. **Configure.**
   - Host `m68k-amigaos*` → `_host_os=amigaos3`, `_host_alias=$_host`.
   - `amigaos3)` branches placed **before** the `amigaos*` cases (around 3012, 7413, 7849).
   - Cross-compile block copied from Atari (around 3907-3979) with `_backend=amigaaga` and `_port_mk`.
   - `amigaaga)` in the backend case (around 4264).
   - Block in `backends/module.mk` (around 431).
   - Flags `-m68020 -msoft-float -mcrt=nix20` in the `CXXFLAGS`/`LDFLAGS`/`ASFLAGS` environment variables.
6. **Overlay.** 1-byte RGB332 at 320×200 is fine: `ThemeEngine` accepts 1 bpp and the GUI's minimum is 320×200. A single 320×256 PAL screen can be used.
7. **Mutex.** Use `SignalSemaphore` (cheap, and allows a mixer task in the future).
   - `update()` must be called from `pollEvent`, `delayMillis` and `updateScreen`.
   - `delayMillis` must `Wait()` on signals, not busy-wait.
8. **Filesystem.** In `morphos-fs.cpp`, `listVolumes` calls `Lock()` while holding `LockDosList`: on OS3 this can deadlock. Copy the names, unlock, then `Lock`.
9. **Stereo audio.** To synchronize the left and right channels: `CMD_STOP` on both, queue the `CMD_WRITE` requests, then `CMD_START` with both unit bits. Buffers of about 2×250 ms.
10. **Graphics.** Start with a single buffer (c2p after `WaitTOF`), then double buffering.
    - Do not port the Atari c2p variants that use SP as a register (`atari-c2p-asm.S:254,455`).
11. **DOTT music.** With OPL disabled there is no music by default. Options: external MIDI via camd, or MAME OPL for 030/060. Recommended default: `music_driver=null`.
12. **Stack.** Use `StackSwap()` in `main()`, at least 320 KB, or `__stack` with `-Wl,-u,___stkswap`.
    - On quit and on fatalError, explicitly close the screen and release Chip RAM and the audio channels.

## Next steps
Follow `PLAN.md` from phase 1 (REA analysis) and phase 2 (configure patch and a skeleton that compiles), then phases 3–10.
