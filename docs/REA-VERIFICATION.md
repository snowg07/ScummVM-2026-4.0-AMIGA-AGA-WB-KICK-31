# Checks with REA: Kickstart 3.1 and our executable

Tools used:
- REA (Ghidra 12.1.4) with m68k `raw-binary` import;
- `tools/hunk2raw.py`, `tools/opcheck.py`, `m68k-amigaos-objdump -m m68k:68020`.

The ROM and the executable were analyzed only locally; the ROM is not included in the repository.

## 1. `mathieeesingbas.library` V40 bug in Kickstart 3.1 (A1200, 40.68)

**Symptom.** On an A1200 without an FPU, the first single-precision float multiplication crashes ScummVM with **guru 8000000B** (line-F exception, i.e. an FPU instruction executed without a coprocessor).
- The minimal test `test/sftest.cpp` shows that `IEEESPAdd` and `IEEESPSub` work, while `IEEESPMul` crashes.
- Double-precision operations (`mathieeedoubbas` from the Workbench disk) work.

**Analysis** (ROM MD5 `646773759326fbac3b2311fd8c8793ee`, SHA-256 `6d43840d…5707`, loaded at `0xF80000`):
- The RomTag of `mathieeesingbas.library` is at `0xFC18B4` (flag `RTF_COLDSTART`, version 40). Its init routine is at `0xFC1AD8`.
- REA, at `0xFC1AE8` (procedure `0xFC1AD8`): `btst.b #0x4,(0x129,A6)`. This is the `AttnFlags & AFF_68881` test, which selects the vector table for `MakeLibrary`:
  - `0xFC1B9C` with an FPU;
  - `0xFC1B78` without an FPU.
- REA `read_bytes 0xFC1B78`: `ffff ffe8 fff6 ffe4 ffc4 0b1c 0a76 ff18 ff50 ff00 ff08 0788 0784 001a 001c fe5e fe3c ffff`.
  - It is a table of relative offsets (marker `0xFFFF`).
  - Entries 13 and 14 (`IEEESPMul` LVO -78, `IEEESPDiv` LVO -84) are `0x001A` and `0x001C`, so they point to `0xFC1B92` and `0xFC1B94`: **inside the table itself**.
- REA `inspect_native_instruction 0xFC1B92` and `0xFC1B96`: status `undecodable`, outside any procedure. They are data, not code.
  - At runtime the CPU executes `001a 001c` (`ori.b`) and then `fe5e`, a line-F opcode, hence a trap and guru 8000000B.
- In the FPU table the same vectors point to real code (`0xFC1970`/`0xFC1980`). The problem affects only Amigas **without** an FPU, i.e. stock A1200s.

**Fix in the port** (`src/backends/platform/amigaaga/amigaaga-mathfix.*`):
- at startup, if `AttnFlags` does not indicate an FPU, `SetFunction` replaces LVO -78 and -84 with software IEEE-754 multiplication and division (round to nearest even, denormals, infinities, NaN);
- on exit the vectors are restored, but only if they are still ours.

**Verification:**
- `test/run_sfmath_test.sh`: 8,000,324 bit-exact cases against the host FPU;
- in emulation on KS 3.1, `sftest` returns `mul 40580000` and `div 3f2aaaab`, the expected IEEE values, without crashing.

## 2. Our executable uses only 68020 instructions, with no FPU or MMU

**`tools/opcheck.py`** on the unstripped executable:
- It examines 11,595 functions, i.e. the C++ symbols with a signature and the C symbols called by `jsr`/`bsr`, for about 1.34 million instructions decoded as 68020.
- Result: **clean**. No FPU, MMU, `move16`, `cinv`/`cpush` or `movec` instructions in the executable code.
- Four sequences are classified as *data islands*: `switch` jump tables and constant tables that gcc places in the code segment. A linear disassembly decodes them as `frestore`, `pmove`, `pflush` and `fsave`/`fsincos`, but they are never executed:
  - `Scumm::ScummEngine::updatePalette()` at `0x131C84` (hunk-relative);
  - `Graphics::create_g_sysfont()` at `0x28A6FA`;
  - `Graphics::create_g_sysfont_big()` at `0x289E76`;
  - `Common::U32String::transcodeChineseT2S()` at `0x33EDAA`.
- `__initlibraries` (libnix startup) contains an `fmove` to `fpcr`/`fpsr`, executed only after `btst #4` on `AttnFlags`, i.e. only when an FPU is present.

**Cross-check with REA/Ghidra** (recursive disassembly that follows the control flow) on the flat image produced by `hunk2raw.py` (base `0x200000`, 102,966 relocations): see section 3.

**Hunk layout** (`hunk2raw.py --summary`):
- CODE 4,433,604 bytes, DATA 6,328, BSS 40,660;
- **no hunks forced into Chip RAM**: only the screen bitplanes (from Intuition) and the two audio buffers (`AllocVec MEMF_CHIP`) go into Chip RAM.

## 3. REA results on the executable image
Image `scummvm.bin` (SHA-256 `f2a41a07…563c`): base `0x200000`, flat address = `0x200000` + address within the hunk. Full Ghidra analysis (default auto-analysis).

| Flat address | Function (nm) | Linear decoding (objdump) | REA/Ghidra |
|---|---|---|---|
| `0x331C84` | `ScummEngine::updatePalette()` | `frestore` | **undecodable**, outside any procedure |
| `0x48A6FA` | `Graphics::create_g_sysfont()` | `pmove` | **undecodable**, outside any procedure |
| `0x489E76` | `Graphics::create_g_sysfont_big()` | `pflush` | **undecodable**, outside any procedure |
| `0x53EDAA` | `U32String::transcodeChineseT2S()` | `fsave`/`fsincos` | **data** |
| `0x459B98` | `amigaC2P020` (c2p asm) | `move.l d2,(a6,a2.l*4)` | decoded within the procedure, scaled indexed addressing (68020) |

Ghidra's recursive disassembly confirms the classification made by `opcheck.py`: the four "FPU/MMU" cases are tables that the code never reaches at run time.

**Conclusion:** the executable requires only a 68020 (or higher), with no FPU or MMU. The only FPU dependencies are those guarded by `AttnFlags`.
