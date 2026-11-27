# ScummVM 2026.4.0 "AGA" for the Amiga 1200 — plan

## Context
- Request: use REA to obtain a version of "ScummVM 4.0" that runs, and runs games, on a standard AGA Amiga 1200. Specified target game: **Day of the Tentacle**.
- "4.0" = ScummVM **2026.4.0** (year-based numbering). The specified source is already unpacked in `/home/user/work/src/scummvm-2026.4.0`.
- **Agreed target:** A1200 with a 68EC020 at 14 MHz, AGA, Kickstart/OS 3.1+ and **8 MB of Fast RAM**. A stock 2 MB machine is not enough: the executable alone is larger than the RAM. The code will be 68020 without FPU, so it also runs on 030/040/060. No RTG, no mandatory AHI.
- ScummVM has no port for AmigaOS 3/m68k: only OS4/MorphOS (PPC) and Atari (m68k, native) exist.
  - Existing reference: NovaCoder's "ScummVM_AGA_030" (Aminet `game/misc`, ScummVM 1.6.0, 68020+, AHI). It is binary-only, so it is the natural target for REA.
- **Role of REA:** ScummVM is open source, so REA is not needed to "decompile ScummVM". It serves two purposes:
  1. understanding how the existing AGA_030 port handles c2p, screen, audio and GUI on the 68020;
  2. verifying that our executable contains no FPU, MMU or 040+ instructions and is truly compatible with a 68020.

## Expected result
- `ScummVM` (AmigaOS hunk executable) with only the **SCUMM v0–v6** engine: DOTT, Monkey 1/2, Indy 3/4, Loom, Zak, Maniac, Sam & Max.
  - Excluded: scumm_7_8, Humongous (HE), highres, 16bit, compressed codecs, cloud, TTS, translations.
- `.lha` archive with a readme in Italian: requirements, installation, performance tips.
- Port sources in the `Esperimenti` repo, with a reproducible build script and REA notes.

## Repository layout (branch `amiga-scummvm`)
```
amiga-scummvm/
  README.md                      requirements, build, tests, limitations
  build.sh                       downloads the 2026.4.0 zip, applies overlay+patches, configures, compiles, creates the .lha
  toolchain.sh                   extracts the amigadev/crosstools:m68k-amigaos image (docker save, no docker run)
  patches/configure.patch        host m68k-amigaos + --backend=amigaaga
  patches/core.patch             small core tweaks, if needed (#ifdef guards)
  overlay/backends/platform/amigaaga/   osystem_amigaaga.{h,cpp}, module.mk, amigaaga.mk
  overlay/backends/graphics/amigaaga/   amigaaga-graphics.{h,cpp}, c2p-c.cpp, c2p-020.S
  overlay/backends/mixer/amigaaga/      amigaaga-mixer.{h,cpp}
  overlay/backends/events/amigaaga/     amigaaga-events.{h,cpp}
  overlay/backends/fs/amigaos3/         amigaos3-fs.{h,cpp}, amigaos3-fs-factory.{h,cpp}
  tools/hunk2raw.py              Amiga hunk → relocated flat image + hunk map (for REA)
  tools/opcheck.py               scan for forbidden opcodes (FPU/MMU/040+)
  test/                          host c2p tests, vamos scripts, FS-UAE config
  docs/RE-ScummVM_AGA_030.md     results of the REA analysis
  dist/ScummVM-AGA-2026.4.0.lha  final package
```
The `a.out` file left in the repo root by an earlier exploration step must be deleted, not committed.

## Phases

### 0. Toolchain and build base
- Toolchain: GCC 16.2 `m68k-amigaos`, NDK 3.2, libnix. Already extracted to `/home/user/work/img/root/opt/m68k-amigaos`; it runs directly on the host.
- `toolchain.sh` makes the extraction reproducible: `docker pull` + `docker save` + `tar`, never `docker run`.
- Flags: `-m68020 -msoft-float -mcrt=nix20 -O2 -fomit-frame-pointer -fno-exceptions`. RTTI stays enabled because the core uses `dynamic_cast`.

### 1. REA: analysis of the reference port (time-box about 1 hour)
1. Download `game/misc/ScummVM_AGA_030.lha` from Aminet and extract it with the toolchain's `lha` into a dedicated folder. It is untrusted data.
2. Inspect the executable:
   - `hunktool` (amitools) or `tools/hunk2raw.py`: hunk list, CHIP/FAST flags, symbols;
   - generate a relocated flat image (base `0x00200000`).
3. `open_binary` with `format: raw-binary`, `architecture: m68k`, `entry_point: 0x00200000`. Then `search_bytes`, `procedure_pseudo_code` and `xrefs` for:
   - **c2p**: merge-network constants `0x00FF00FF`, `0x0F0F0F0F`, `0x33333333`, `0x55555555`; use of `WriteChunkyPixels`/`WritePixelArray8`; `Forbid`/`Permit`;
   - **screen**: intuition LVO calls (`OpenScreenTagList` -612) and the tags used (mode, PAL, depth, double buffering);
   - **audio**: AHI and sample rate;
   - **16→8-bit GUI**: conversion tables or fixed palette;
   - **timer** and **absence of FPU instructions**.
4. Annotate the key functions in REA and write `docs/RE-ScummVM_AGA_030.md`: reusable design choices and evidence, without copying code.
5. `close_binary`.

### 2. Configure and skeleton (compilable "null" build)
- `configure.patch`:
  - a new host branch `m68k-amigaos*` with a `_host_os` that does not match the OS4/PPC `amigaos*` cases (`-mlongcall`, `AMIGAOS=1`, plugins, `-flto`, dialog), with `_host_alias` for ar/ranlib/strip/strings;
  - a new `--backend=amigaaga` modeled on the atari branch (around line 4281): `-DAMIGAAGA -DSCUMM_OPTIMISED_CODE -DDISABLE_DOSBOX_OPL -DDISABLE_FANCY_THEMES`, release `-DNDEBUG -DREDUCE_MEMORY_USAGE`, codecs/scalers off, `_port_mk=backends/platform/amigaaga/amigaaga.mk`.
- Configure command:
  ```
  --host=m68k-amigaos --backend=amigaaga --enable-release --disable-all-engines --enable-engine=scumm
  --disable-highres --disable-16bit --disable-mt32emu --disable-fluidsynth --disable-translation
  --disable-detection-full --disable-cloud --disable-libcurl --disable-sdlnet --disable-tts --disable-bink
  --disable-png --disable-jpeg --disable-gif --disable-freetype2 --disable-mad --disable-vorbis
  --disable-flac --disable-theoradec --disable-mpeg2 --disable-faad --opengl-mode=none
  ```
- First milestone: a successful link of a minimal OSystem based on `backends/platform/null/null.cpp`, plus the OS3 fs.
- **Smoke test with vamos** (amitools from PyPI, 68020 CPU): `--version`, `--list-engines`, `--detect --path=<DOTT demo>`. This works because `processSettings` (`base/main.cpp:543`) runs before `initBackend()` (`:579`).

### 3. OS3 filesystem — `backends/fs/amigaos3`
- Port of `backends/fs/morphos/morphos-fs.cpp`, which already uses the dos.library v36 calls (Lock/Examine/ExNext/NameFromLock/ParentDir/LockDosList); plus the factory.
- Files opened with `StdioStream` (libnix) and a large `setvbuf` buffer for speed.
- Config in `PROGDIR:scummvm.ini`; saves in `PROGDIR:saves` via `DefaultSaveFileManager`.

### 4. OSystem `amigaaga`
- Atari model: `ModularMixerBackend + ModularGraphicsBackend`, null mutex, single-threaded polling design. `update()` = `DefaultTimerManager::checkTimers()` + audio refill, called from `pollEvent` and `delayMillis`.
- `getMillis` with timer.device (`GetSysTime`/`ReadEClock`). `delayMillis` waits on timer.device in short slices, without busy-waiting, and calls `update()`.
- Stack: at least 300 KB via `StackSwap` in `main()`, because the reference requires 300000.
- Startup from Shell and from Workbench (libnix handles WBStartup). Log in `PROGDIR:scummvm.log`.

### 5. AGA graphics — `backends/graphics/amigaaga`
- Custom intuition screen, 320×200 (centered on PAL), LORES with 8 bitplanes; borderless backdrop window for IDCMP; system pointer hidden.
- Chunky buffer in Fast RAM; bitplanes in Chip RAM. **Dirty-rect c2p**:
  1. first a C version (reference, tested on the host against a pixel-by-pixel c2p);
  2. then a 68020 asm version derived from the Atari merge network (`backends/graphics/atari/atari-c2p-asm.S`), with output to separate bitplanes and without using SP as a register.
- Double buffering with `AllocDBufInfo`/`ChangeVPBitMap`; palette with `LoadRGB32`; `setShakePos` via an offset.
- Software cursor composited into the chunky buffer, with old and new dirty rects.
- **1-byte RGB332 GUI overlay** at 320×200 with a fixed palette, like Atari lite. This is fine because `ThemeEngine` supports 1 bpp and the minimum is 320×200 (`gui/gui-manager.cpp:134`). In the in-game menu the background is the game converted to RGB332.

### 6. Input — `backends/events/amigaaga`
- IDCMP `RAWKEY`/`MOUSEMOVE` (`REPORTMOUSE`)/`MOUSEBUTTONS` (`RMBTRAP`).
- rawkey → `Common::KeyCode` table plus `MapRawKey` for characters; `makeKeyboardRepeatingEventSource`.
- Mouse coordinates 1:1 with the game screen. F5 key for the ScummVM menu.

### 7. Paula audio — `backends/mixer/amigaaga`
- audio.device: two channels (left and right) with the same mono buffer, i.e. centered sound.
- Two queued `CMD_WRITE` requests (double buffer in Chip RAM), period = PAL/NTSC clock ÷ sample rate.
- Default rate 11025 Hz, configurable with `output_rate`.
- 32-bit `MixerImpl` → clamp to signed 8-bit, like `_downsample` in `backends/mixer/atari/atari-mixer.cpp`; polled refill in `update()`.
- **DOTT music:** iMuse wants AdLib/MIDI. OPL emulation on a 14 MHz 020 is too heavy, so by default music is off and only digital voices/effects play (DOTT CD: uncompressed `MONSTER.SOU`).
  - MAME OPL stays compiled in as an option for 030/060.
  - External MIDI support via camd.library, adapting `backends/midi/camd.cpp`, is an optional final extension.

### 8. 68020 optimizations
- Enable `USE_M68K_COSTUME_ASM` and `USE_M68K_GFX_ASM` (existing SCUMM asm, `engines/scumm/m68k/*.S`, `gfxM68K.S`), checking the syntax with bebbo's gas and the `_` prefix.
- Measure in FS-UAE in cycle-exact A1200 mode and optimize c2p and mixer where needed.

### 9. Verification
- **Test data:**
  - `tentacle.000`/`tentacle.001` provided for testing:
    - it is a valid SCUMM v6 index (RNAM/MAXS/DROO…, 44 rooms; `.001` = 5.5 MB LECF);
    - the MD5 `8f1e6b98…` is not in the `engines/scumm/scumm-md5.h` table, so it is probably a demo or a variant: ScummVM will report an "unknown MD5" but must start it.
    - They are copied to `/home/user/work/testdata/dott-user/` (outside the repo) and **must never be committed** because they are copyrighted game data.
  - In addition, the official non-interactive demo as a second set.
- **Host:** unit test of the C c2p against the reference.
- **vamos (68020):**
  - `--version`, `--list-engines`, `--detect` on the DOTT demo (`downloads.scummvm.org/frs/demos/scumm/dott-dos-ni-demo-en.zip`);
  - test of the asm c2p against the C version, run under 68020 emulation.
- **FS-UAE 3.2.35** (Ubuntu deb) under Xvfb:
  - A1200 config: 68020 14 MHz, AGA, 2 MB Chip + 8 MB Fast, built-in AROS ROM or a Kickstart 3.x provided for testing;
  - mapped HD with ScummVM and the DOTT demo, and a `startup-sequence` that starts it;
  - screenshots of the launcher and of the demo running, FPS measurement and audio check (FS-UAE WAV recording).
- **REA on our binary:**
  - `hunk2raw.py` → `open_binary` raw m68k / rizin;
  - `opcheck.py`: no F-line FPU opcodes, no disallowed `MOVE16`/`CINV`/`CPUSH`/`PMOVE`/`MOVEC`;
  - hunk sizes, only bitplanes and audio in Chip RAM.
- **Memory:** in FS-UAE with 8 MB Fast, check the free RAM during the demo with `avail`.

### 10. Delivery
- Commit and push to the `amiga-scummvm` branch: sources, scripts, docs, `.lha`. No PR unless requested.
- Final report:
  - actual requirements;
  - what works, what has been verified in emulation and what remains to be tested on real hardware;
  - limitations: no AdLib music on the 020, no compressed audio, SCUMM engine only.

## Main risks
- **DOTT performance on a 14 MHz 020.** Probably playable but slow in busy scenes.
  - Mitigations: dirty-rect asm c2p, 11 kHz mono, SCUMM asm.
  - If that is not enough, document the 030 as recommended.
- **AROS ROM in FS-UAE.** Possible incompatibilities; in that case a separately provided Kickstart 3.x or a test on real hardware is needed.
- **Executable size.** Estimated 3–4 MB with SCUMM only: with 8 MB Fast there is headroom, to be verified.
