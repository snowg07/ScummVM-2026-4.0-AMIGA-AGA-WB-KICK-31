# How NovaCoder's ScummVM_AGA_030 works

A look at NovaCoder's closed AGA port (ScummVM 1.6.0) before writing this one, to see how it handles the screen, c2p and audio on a 68020. Techniques only, no code taken.

- Archive `aminet.net/game/misc/ScummVM_AGA_030.lha`, SHA-256 `ee05b2f8e04ae12b69b5268057a7cce54760861bfbde58ca02874225dc992d98`.
- Executable `ScummVM/ScummVM`, 10,062,388 bytes, `$VER: ScummVM 1.6.0.06`.
- Flat image made with `tools/hunk2raw.py` (base 0x200000), read with Ghidra and `m68k-amigaos-objdump`. The `src.zip` in the archive doesn't match the binary, so it was only used as a hint. Things marked *(inferred)* were not confirmed in the binary.

## Layout

| # | type | bytes | load |
|---|------|------|------|
| 0 | CODE (+.rodata) | 9,112,480 | 0x200000 |
| 1 | DATA | 467,692 | 0xab0ba0 |
| 2 | BSS | 234,388 | 0xb22e90 |
| 3 | CODE (c2p) | 800 | 0xb5c228 |
| 4 | BSS (c2p) | 40,968 | 0xb5c548 |

No Chip hunks, about 9.86 MB once loaded, far too much for 8 MB of Fast RAM. Opens `ahi.device`, `timer.device`, `camd.library`, no `audio.device`.

## c2p
Kalms' c2p1x1_8_c5_030 in its own hunk. It patches its own displacements for the plane size (`CacheClearU` afterwards), does 5 merges for 32 pixels per loop in two passes: planes 0-3 straight to Chip RAM, planes 4-7 through a 40 KB Fast buffer. Needs contiguous planes. `updateScreen` converts the whole screen on every dirty frame, no dirty rectangles.

## Screen
`BestModeIDA` with a fixed PAL monitor id, then `OpenScreenTagList` with a custom bitmap. Each of the two buffers is a single `AllocRaster(w, 8*h)` with contiguous planes; double buffering with `ChangeScreenBuffer`, without waiting on the safe message.

## GUI and cursor
The overlay is 16-bit (RGB565 *(inferred)*), turned into 8-bit through a 64 KB lookup table loaded from `overlay.map` (293 KB text file) with an adaptive palette in `overlay.pal`. The OS pointer is hidden with an empty sprite and the cursor is drawn into the chunky buffer, so every mouse move means a full-screen c2p *(inferred)*.

## Audio and timer
A process "ScummVM AHI Mixer" (32 KB stack, priority from the config) with two linked AHI requests, 16-bit stereo, 1024 samples at 11025 Hz. Shutdown with CTRL-C and a flag. `getMillis()` is `clock()*10` on top of `DateStamp`, so 20 ms resolution.

## CPU
Plain 68020 code (`muls.l`, `extb.l`, bitfields, `bsr.l`), no FPU instructions, floats through the mathieee libraries.

## What this port does differently
- Engines split over several executables so each one fits in 8 MB.
- c2p of the changed tiles only, compared with the previous frame.
- RGB332 overlay with a fixed palette instead of the lookup table and its 293 KB file.
- `audio.device` straight to Paula, buffers in Chip RAM, a refill process of its own.
- `getMillis()` from timer.device, `delayMillis()` waiting on signals.
