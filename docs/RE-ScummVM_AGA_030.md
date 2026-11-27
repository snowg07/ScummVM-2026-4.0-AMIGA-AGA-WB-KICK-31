# RE of ScummVM_AGA_030 (NovaCoder, ScummVM 1.6.0.06)

## Purpose and method

Interoperability/design study of NovaCoder's closed-source AGA port, as a reference for our native A1200 backend. No code was copied: we describe techniques.

- Archive: `aminet.net/game/misc/ScummVM_AGA_030.lha`, SHA-256 `ee05b2f8e04ae12b69b5268057a7cce54760861bfbde58ca02874225dc992d98`.
- Executable `ScummVM/ScummVM` (10 062 388 B), SHA-256 `24890e1c62a539ed4226924aa94a005b217271107559de7ca517d580ea59b85e`; build "Sep 4 2026 22:06:03", `$VER: ScummVM 1.6.0.06`.
- Flat image (`tools/hunk2raw.py`, base 0x00200000) SHA-256 `eb5a9b7a…cb3b8b`, analyzed with REA/Ghidra 12.1.4 (raw-binary m68k) + `m68k-amigaos-objdump` (linear sweep) + Python scripts to catalog the LVO calls.
- The archive includes `src.zip` (backend sources, files dated June 2026). **It does not match the binary** (see below): we used it only as a hint, and every statement below is verified in the binary except where marked *(inferred)*.

Addresses = flat image; `h0+0x…` = offset within the hunk.

## Executable structure

| # | type | bytes | flags | load |
|---|------|------|------|------|
| 0 | CODE (+.rodata) | 9 112 480 | ANY | 0x200000 |
| 1 | DATA | 467 692 | ANY | 0xab0ba0 |
| 2 | BSS | 234 388 | ANY | 0xb22e90 |
| 3 | CODE (c2p asm) | 800 | ANY | 0xb5c228 |
| 4 | BSS (c2p) | 40 968 | ANY | 0xb5c548 |

No CHIP hunks, no SYMBOL/DEBUG; 120 301 RELOC32. Total ≈ 9.86 MB loaded. The auto-opened library bases (libnix-style startup) are a (base, name) table in DATA at 0xb22d70: dos, intuition, graphics, mathieeedoubtrans, mathieeedoubbas, mathieeesingbas, utility, keymap. Opened explicitly: `ahi.device`, `timer.device`, `camd.library`. No `audio.device`, `lowlevel.library`, `input.device`.

## c2p

Hunk 3 = Kalms routine **c2p1x1_8_c5_030** (names confirmed by the header in `src.zip`, code observed):

- `0xb5c228` (h3+0x000) *smcinit*: computes scroffs and the pixel count, then **self-modifies** the displacements `bplsize`, `-bplsize-4`, `2*bplsize`, `4*bplsize` inside the loop (default 0x2800 = 320×256/8) and calls `CacheClearU` (exec −636).
- `0xb5c2c6` (h3+0x09E) conversion: 5 merges (0xF0F0F0F0/4, swap word/16, 0x33333333/2, 0x00FF00FF/8, 0x55555555/1), 32 pixels per iteration. **Two passes**: the first writes planes 0–3 directly to chip RAM and saves the other half in a 40 960 B temporary fast buffer (BSS h4+8, 0xb5c550); the second reads the buffer back and writes planes 4–7 (+4·bplsize). Chip writes are interleaved with ALU work.
- No Forbid/Permit, no blitter, SP not used as a register (only a push of a1); a6 holds the constant 0x00FF00FF. No `WriteChunkyPixels`/`WritePixelArray8`.
- Requires **contiguous** planes and a fixed stride; the pixel count is written per frame at `0xb5c54c`.
- Usage (`updateScreen` 0x3faf78, h0+0x1faf78): **full screen** on every "dirty" frame, no dirty rects. Three sources: 8-bit overlay, aspect-corrected buffer, or game screen.
- Aspect correction (absent from `src.zip`): `0x3fae74` replicates rows nearest-neighbor (memcpy per row, integer division) into a chunky buffer 240/256 rows tall, then c2p of the whole buffer.

## Screen and double buffering

`createHardwareScreen` 0x3fb5d0:
- `BestModeIDA` (gfx −1050, 0x3fb662) with NominalW/H, DesiredW/H, Depth 8, **fixed MonitorID 0x00021000 (PAL)**; then `FindDisplayInfo`/`GetDisplayInfoData(DTAG_DIMS)` and a check of MaxDepth ≥ 8 and of the nominal dimensions.
- `OpenScreenTagList` (0x3fb7a4): SA_Depth 8, SA_DisplayID=result, SA_Left/Top 0, SA_Width/Height, SA_Type 0x4F (CUSTOMSCREEN|CUSTOMBITMAP), SA_Quiet 1, SA_ShowTitle 0, SA_Draggable 0, SA_Exclusive 1, SA_AutoScroll 0, SA_BitMap → static bitmap 0xb25e68.

`loadGFXMode` 0x3fb8da: for each of the 2 buffers **a single `AllocRaster(w, 8·h)`** (contiguous planes in chip RAM), memset, `InitBitMap(8,w,h)`, Planes[i]=base+i·RASSIZE; 320×<256 is extended to 256 rows (PAL). Then `AllocScreenBuffer` ×2 on custom bitmaps (0x3fba28/0x3fba4e), c2p init, borderless backdrop window, `ScreenToFront`, `ActivateWindow`.
Flip: c2p into the hidden buffer → `ChangeScreenBuffer` (0x3fb00a) → index toggle (0xb25e64). **No SafeToWrite/DispChanged port and no WaitTOF** in the normal path (WaitTOF ×2 only at shutdown, 0x3fa7ea).

## Palette and 16→8-bit GUI

- Game palette: `LoadRGB32` (0x3fac18) only on the dirty range.
- Overlay: 16-bit **RGB565** surface (inferred statistically: the map matches the nearest color in 413/600 RGB565 samples versus 80/600 for RGB555) + a 65 536-byte LUT on the heap (`this+0x142`). Inner loop `0x3fb1ce`: `move.w (a2)+,d1; move.b (a0,d1.l),(a1)+` (the LUT base is reloaded for every pixel).
- The LUT and the palette are external files: `overlay.map` (65 536 ASCII lines, 293 KB, read with `fscanf("%d")` at 0x3fbe50) and `overlay.pal` (JASC-PAL, 256 adaptive colors, 251 used).

## Cursor

`SetPointer(win, empty 1×16 sprite)` (0x3fbac8) hides the OS pointer. The cursor is **software**: drawn into the chunky buffer before the c2p and restored afterwards (`0x3faee2`, CopyMem per row). *(inferred from src)* every mouse movement marks the screen dirty ⇒ full-screen c2p.

## Audio

- Init 0x3b6b2a: `mixer_priority` default 1; `output_rate` limited to 8000–44 100 (default in the code 8000; the supplied ini sets 11025). Samples per buffer: 8192, halved while `n·16 > freq·2` ⇒ **1024 at 11025 Hz** (≈93 ms), 4 B/sample.
- `CreateNewProc` (dos −498, 0x3b6e2e) with NP_Name "ScummVM AHI Mixer", **NP_Priority** = priority, NP_StackSize 32768, NP_Entry 0x3b670c.
- Thread: `CreateMsgPort`, two `CreateIORequest(80)`, `ahir_Version` 4, `OpenDevice("ahi.device", 0)`; two `AllocVec(MEMF_PUBLIC|MEMF_CLEAR)` buffers (not chip). Loop: CMD_WRITE, `ahir_Type`=3 (**AHIST_S16S**), Frequency, Volume 0x10000, Position 0x8000, **ahir_Link** to the pending request, `mixCallback` → `SendIO`, `Wait(CTRL_C | port)`.
- Shutdown (0x3b6564): `Forbid`; `Signal(thread, SIGBREAKF_CTRL_C)`; `Permit`; then a wait for the exit flag with `Delay(2)` and a 5000 ms timeout. The only Forbid/Permit outside the startup code.
- OSystem mutex = `SignalSemaphore` (AllocVec 46 + InitSemaphore/Obtain/Release, 0x389a0e–0x389a72).

## Timer

- `timer.device` UNIT_MICROHZ (OpenDevice 0x38a1ee) only if `high_resolution_timer` is set; `delayMillis` 0x389918: TR_ADDREQUEST + `DoIO`, otherwise `Delay((ms+19)/20)`.
- `getMillis` 0x389904 = `clock()*10`; `clock()` 0xaaf990 uses **`DateStamp`** ⇒ 20 ms resolution. No `GetSysTime`/`ReadEClock`.

## Instruction set

- Compiled for the **68020**: ~11 300 MULS.L/DIVU.L, ~2 900 EXTB.L, bitfield instructions, BSR.L everywhere (linear sweep).
- **No FPU**: zero `fmove.d/fmul/fmovem`; the few F-line/MOVE16/CINV decodings are in data areas. Floating point goes through the mathieee libraries.

## Lessons for our port

1. **RAM budget**: 9.86 MB loaded does not fit in 8 MB of fast RAM; select engines/plugins and check with `hunk2raw.py --summary`.
2. The two-pass Kalms c2p with a fast buffer and SMC is a good base for the 020; add **dirty rows** (32-pixel granularity) or a comparison with the previous frame: NovaCoder converts 80 KB of chip RAM on every update.
3. A single chip block per buffer (contiguous planes) + `InitBitMap`; double buffering with `ChangeScreenBuffer`, but **use `dbi_SafeMessage`** (or WaitTOF) before rewriting the buffer that was just released.
4. Mode: BestModeID with a DisplayInfo check; do not hard-code the PAL monitor.
5. Cursor: AGA hardware sprite when possible; otherwise c2p of the cursor rectangle only.
6. An RGB332 overlay eliminates the LUT and the 293 KB file; load the 332 palette with LoadRGB32 when the overlay is switched, and the game palette only for dirty ranges.
7. Audio: replicate the double buffering with a thread of configurable priority (NP_Priority), power-of-2 buffers of ~1/16–1/10 s, shutdown via CTRL_C + flag with a timeout; with audio.device the buffers must be in **chip** RAM.
8. Time: `getMillis` from `ReadEClock`/`GetSysTime`, not `clock()`; `delayMillis` with TR_ADDREQUEST.
9. Real mutexes (SignalSemaphore) between main and mixer.
10. `-m68020`, soft-float; no CHIP allocation in the hunks.

## Limitations of the analysis

- Static analysis only; no execution and no performance measurements.
- Ghidra (raw import) does not create functions reached only through vtables (e.g. `updateScreen`); objdump was used for those; REA names/annotations are session-local (exported to `/home/user/work/re/novacoder/flat/rea-evidence-ScummVM_AGA_030.json`).
- Heuristic LVO census (last `movea.l base,a6` within 48 B); F-line census on a linear sweep.
- RGB565 format inferred statistically; event handling, CAMD and the overlay palette swap not verified in the binary.
- `src.zip` differs from the binary (thread name/stack/priority, mutex, aspect scaler, screen tags).
- amitools/hunktool drops a repeated RELOC32 group targeting the same hunk (65 535 entries in hunk 0); `hunk2raw.py` handles it (verified: 65 535/65 535 sites).
