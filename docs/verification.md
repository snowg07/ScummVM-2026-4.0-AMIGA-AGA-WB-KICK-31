# Kickstart 3.1 math bug and 68020-only check

Tools: Ghidra 12.1.4 (m68k raw-binary import), `tools/hunk2raw.py`, `tools/opcheck.py`, `m68k-amigaos-objdump -m m68k:68020`. The ROM was only examined locally and is not in the repository.

## mathieeesingbas.library V40 (A1200 ROM 40.68)

On an A1200 without FPU the first single precision multiplication crashed with guru 8000000B (line-F, an FPU opcode without an FPU). `test/sftest.cpp` showed `IEEESPAdd`/`IEEESPSub` working and `IEEESPMul` crashing. The double precision libraries from the Workbench disk are fine.

ROM MD5 `646773759326fbac3b2311fd8c8793ee`, loaded at `0xF80000`:
- RomTag of `mathieeesingbas.library` at `0xFC18B4` (`RTF_COLDSTART`, V40), init at `0xFC1AD8`.
- `0xFC1AE8`: `btst.b #4,(0x129,a6)`, i.e. `AttnFlags & AFF_68881`, picks the vector table for `MakeLibrary`: `0xFC1B9C` with FPU, `0xFC1B78` without.
- The no-FPU table at `0xFC1B78`: `ffff ffe8 fff6 ffe4 ffc4 0b1c 0a76 ff18 ff50 ff00 ff08 0788 0784 001a 001c fe5e fe3c ffff` (relative offsets, `0xFFFF` terminated). Entries 13 and 14, `IEEESPMul` (LVO -78) and `IEEESPDiv` (LVO -84), are `0x001A` and `0x001C`: they point to `0xFC1B92`/`0xFC1B94`, inside the table.
- Ghidra can't decode those addresses, they are data. The CPU runs `001a 001c` (`ori.b`) and then hits `fe5e`, a line-F opcode.
- In the FPU table the same entries point to real code (`0xFC1970`/`0xFC1980`), so only machines without FPU are affected, i.e. stock A1200s.

Workaround (`amigaaga-mathfix.*`): if `AttnFlags` shows no FPU, `SetFunction` puts software IEEE-754 mul/div (round to nearest even, denormals, inf, NaN) on LVO -78/-84; they are restored on exit if still ours. `test/run_sfmath_test.sh` compares them bit for bit with the host FPU on 8,000,324 cases; on KS 3.1 `sftest` now prints `mul 40580000`, `div 3f2aaaab`.

## No FPU, MMU or 040+ instructions

`tools/opcheck.py` on the unstripped executable: 11,595 functions, about 1.34 million instructions decoded as 68020, nothing flagged. Four spots decode as FPU/MMU opcodes in a linear disassembly but are jump or constant tables gcc puts in the code section, never executed:

| Flat address | Function | objdump | Ghidra |
|---|---|---|---|
| `0x331C84` | `ScummEngine::updatePalette()` | `frestore` | not decodable, outside any function |
| `0x48A6FA` | `Graphics::create_g_sysfont()` | `pmove` | not decodable, outside any function |
| `0x489E76` | `Graphics::create_g_sysfont_big()` | `pflush` | not decodable, outside any function |
| `0x53EDAA` | `U32String::transcodeChineseT2S()` | `fsave`/`fsincos` | data |

(flat image from `hunk2raw.py`, base `0x200000`, 102,966 relocations.) libnix's `__initlibraries` has an `fmove` to `fpcr`/`fpsr`, only reached after `btst #4` on `AttnFlags`.

Hunks: CODE 4,433,604 bytes, DATA 6,328, BSS 40,660, nothing forced into Chip RAM. Chip RAM is only used for the screen bitplanes and the audio buffers.
