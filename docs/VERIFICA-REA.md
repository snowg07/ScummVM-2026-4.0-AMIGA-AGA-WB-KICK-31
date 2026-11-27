# Verifiche con REA: Kickstart 3.1 e il nostro eseguibile

Strumenti usati:
- REA (Ghidra 12.1.4) con import `raw-binary` m68k;
- `tools/hunk2raw.py`, `tools/opcheck.py`, `m68k-amigaos-objdump -m m68k:68020`.

ROM ed eseguibile sono stati analizzati solo in locale; la ROM non è inclusa nel repository.

## 1. Bug di `mathieeesingbas.library` V40 nella Kickstart 3.1 (A1200, 40.68)

**Sintomo.** Su un A1200 senza FPU, la prima moltiplicazione float a singola precisione fa andare in crash ScummVM con **guru 8000000B** (eccezione line-F, cioè istruzione FPU senza coprocessore).
- Il test minimo `test/sftest.cpp` mostra che `IEEESPAdd` e `IEEESPSub` funzionano, mentre `IEEESPMul` va in crash.
- Le operazioni in doppia precisione (`mathieeedoubbas` dal disco del Workbench) funzionano.

**Analisi** (ROM MD5 `646773759326fbac3b2311fd8c8793ee`, SHA-256 `6d43840d…5707`, caricata a `0xF80000`):
- La RomTag di `mathieeesingbas.library` è a `0xFC18B4` (flag `RTF_COLDSTART`, versione 40). La sua init è a `0xFC1AD8`.
- REA, a `0xFC1AE8` (procedura `0xFC1AD8`): `btst.b #0x4,(0x129,A6)`. È il test di `AttnFlags & AFF_68881`, che sceglie la tabella dei vettori per `MakeLibrary`:
  - `0xFC1B9C` con FPU;
  - `0xFC1B78` senza FPU.
- REA `read_bytes 0xFC1B78`: `ffff ffe8 fff6 ffe4 ffc4 0b1c 0a76 ff18 ff50 ff00 ff08 0788 0784 001a 001c fe5e fe3c ffff`.
  - È una tabella a offset relativi (marcatore `0xFFFF`).
  - Le voci 13 e 14 (`IEEESPMul` LVO -78, `IEEESPDiv` LVO -84) valgono `0x001A` e `0x001C`, quindi puntano a `0xFC1B92` e `0xFC1B94`: **dentro la tabella stessa**.
- REA `inspect_native_instruction 0xFC1B92` e `0xFC1B96`: stato `undecodable`, fuori da ogni procedura. Sono dati, non codice.
  - A runtime la CPU esegue `001a 001c` (`ori.b`) e poi `fe5e`, un opcode line-F, quindi trap e guru 8000000B.
- Nella tabella per FPU gli stessi vettori puntano a codice vero (`0xFC1970`/`0xFC1980`). Il problema riguarda solo gli Amiga **senza** FPU, cioè gli A1200 di serie.

**Correzione nel port** (`src/backends/platform/amigaaga/amigaaga-mathfix.*`):
- all'avvio, se `AttnFlags` non indica una FPU, `SetFunction` sostituisce LVO -78 e -84 con moltiplicazione e divisione IEEE-754 in software (arrotondamento al pari più vicino, denormali, infiniti, NaN);
- all'uscita i vettori vengono ripristinati, solo se sono ancora i nostri.

**Verifica:**
- `test/run_sfmath_test.sh`: 8.000.324 casi bit-esatti contro la FPU dell'host;
- in emulazione su KS 3.1 `sftest` restituisce `mul 40580000` e `div 3f2aaaab`, i valori IEEE attesi, senza crash.

## 2. Il nostro eseguibile usa solo istruzioni 68020 senza FPU né MMU

**`tools/opcheck.py`** sull'eseguibile non strippato:
- Esamina 11.595 funzioni, cioè i simboli C++ con firma e i simboli C chiamati da `jsr`/`bsr`, per circa 1,34 milioni di istruzioni decodificate come 68020.
- Risultato: **pulito**. Nessuna istruzione FPU, MMU, `move16`, `cinv`/`cpush` o `movec` nel codice eseguibile.
- Quattro sequenze sono classificate come *isole di dati*: tabelle di salto degli `switch` e tabelle costanti che gcc mette nel segmento di codice. Una disassemblazione lineare le decodifica come `frestore`, `pmove`, `pflush` e `fsave`/`fsincos`, ma non vengono mai eseguite:
  - `Scumm::ScummEngine::updatePalette()` a `0x131C84` (relativo all'hunk);
  - `Graphics::create_g_sysfont()` a `0x28A6FA`;
  - `Graphics::create_g_sysfont_big()` a `0x289E76`;
  - `Common::U32String::transcodeChineseT2S()` a `0x33EDAA`.
- `__initlibraries` (avvio di libnix) contiene `fmove` verso `fpcr`/`fpsr`, eseguito solo dopo `btst #4` su `AttnFlags`, cioè solo con FPU presente.

**Controllo incrociato con REA/Ghidra** (disassemblazione ricorsiva che segue il flusso di controllo) sull'immagine piatta prodotta da `hunk2raw.py` (base `0x200000`, 102.966 rilocazioni): vedi la sezione 3.

**Layout degli hunk** (`hunk2raw.py --summary`):
- CODE 4.433.604 byte, DATA 6.328, BSS 40.660;
- **nessun hunk forzato in Chip RAM**: in Chip RAM vanno solo i bitplane dello schermo (da Intuition) e i due buffer audio (`AllocVec MEMF_CHIP`).

## 3. Risultati REA sull'immagine dell'eseguibile
Immagine `scummvm.bin` (SHA-256 `f2a41a07…563c`): base `0x200000`, indirizzo piatto = `0x200000` + indirizzo nell'hunk. Analisi Ghidra completa (auto-analysis di default).

| Indirizzo piatto | Funzione (nm) | Decodifica lineare (objdump) | REA/Ghidra |
|---|---|---|---|
| `0x331C84` | `ScummEngine::updatePalette()` | `frestore` | **undecodable**, fuori da ogni procedura |
| `0x48A6FA` | `Graphics::create_g_sysfont()` | `pmove` | **undecodable**, fuori da ogni procedura |
| `0x489E76` | `Graphics::create_g_sysfont_big()` | `pflush` | **undecodable**, fuori da ogni procedura |
| `0x53EDAA` | `U32String::transcodeChineseT2S()` | `fsave`/`fsincos` | **data** |
| `0x459B98` | `amigaC2P020` (c2p asm) | `move.l d2,(a6,a2.l*4)` | decodificata nella procedura, indirizzamento indicizzato con scala (68020) |

La disassemblazione ricorsiva di Ghidra conferma la classificazione di `opcheck.py`: i quattro casi "FPU/MMU" sono tabelle che il codice non raggiunge mai in esecuzione.

**Conclusione:** l'eseguibile richiede solo un 68020 (o superiore) senza FPU né MMU. Le uniche dipendenze dalla FPU sono quelle protette da `AttnFlags`.
