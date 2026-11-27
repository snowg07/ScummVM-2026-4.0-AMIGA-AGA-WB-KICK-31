# RE di ScummVM_AGA_030 (NovaCoder, ScummVM 1.6.0.06)

## Scopo e metodo

Studio di interoperabilità/design del port AGA chiuso di NovaCoder, come riferimento per il nostro backend nativo A1200. Nessun codice copiato: descriviamo tecniche.

- Archivio: `aminet.net/game/misc/ScummVM_AGA_030.lha`, SHA-256 `ee05b2f8e04ae12b69b5268057a7cce54760861bfbde58ca02874225dc992d98`.
- Eseguibile `ScummVM/ScummVM` (10 062 388 B), SHA-256 `24890e1c62a539ed4226924aa94a005b217271107559de7ca517d580ea59b85e`; build "Sep 4 2026 22:06:03", `$VER: ScummVM 1.6.0.06`.
- Immagine piatta (`tools/hunk2raw.py`, base 0x00200000) SHA-256 `eb5a9b7a…cb3b8b`, analizzata con REA/Ghidra 12.1.4 (raw-binary m68k) + `m68k-amigaos-objdump` (sweep lineare) + script Python per censire le chiamate LVO.
- L'archivio include `src.zip` (sorgenti del backend, file datati giugno 2026). **Non corrisponde al binario** (vedi sotto): l'abbiamo usato solo come indizio e ogni affermazione qui sotto è verificata nel binario salvo dove marcato *(dedotto)*.

Indirizzi = immagine piatta; `h0+0x…` = offset nel hunk.

## Struttura dell'eseguibile

| # | tipo | byte | flag | load |
|---|------|------|------|------|
| 0 | CODE (+.rodata) | 9 112 480 | ANY | 0x200000 |
| 1 | DATA | 467 692 | ANY | 0xab0ba0 |
| 2 | BSS | 234 388 | ANY | 0xb22e90 |
| 3 | CODE (c2p asm) | 800 | ANY | 0xb5c228 |
| 4 | BSS (c2p) | 40 968 | ANY | 0xb5c548 |

Nessun hunk CHIP, nessun SYMBOL/DEBUG; 120 301 RELOC32. Totale ≈ 9,86 MB caricati. Le basi di libreria auto-aperte (startup stile libnix) sono una tabella (base, nome) in DATA a 0xb22d70: dos, intuition, graphics, mathieeedoubtrans, mathieeedoubbas, mathieeesingbas, utility, keymap. Aperti esplicitamente: `ahi.device`, `timer.device`, `camd.library`. Nessun `audio.device`, `lowlevel.library`, `input.device`.

## c2p

Hunk 3 = routine Kalms **c2p1x1_8_c5_030** (nomi confermati dall'header in `src.zip`, codice osservato):

- `0xb5c228` (h3+0x000) *smcinit*: calcola scroffs e numero pixel, poi **auto-modifica** gli spiazzamenti `bplsize`, `-bplsize-4`, `2*bplsize`, `4*bplsize` dentro il loop (default 0x2800 = 320×256/8) e chiama `CacheClearU` (exec −636).
- `0xb5c2c6` (h3+0x09E) conversione: 5 fusioni (0xF0F0F0F0/4, swap word/16, 0x33333333/2, 0x00FF00FF/8, 0x55555555/1), 32 pixel per iterazione. **Due passate**: la prima scrive i piani 0–3 direttamente in chip e salva l'altra metà in un buffer temporaneo fast di 40 960 B (BSS h4+8, 0xb5c550); la seconda rilegge il buffer e scrive i piani 4–7 (+4·bplsize). Le scritture chip sono intercalate con l'ALU.
- Niente Forbid/Permit, niente blitter, SP non usato come registro (solo push di a1); a6 contiene la costante 0x00FF00FF. Nessun `WriteChunkyPixels`/`WritePixelArray8`.
- Richiede piani **contigui** e passo fisso; il numero di pixel è scritto per frame in `0xb5c54c`.
- Uso (`updateScreen` 0x3faf78, h0+0x1faf78): **schermo intero** ad ogni frame "dirty", nessun dirty-rect. Tre sorgenti: overlay 8 bit, buffer aspect-corretto, o schermo di gioco.
- Correzione aspect (assente in `src.zip`): `0x3fae74` replica righe nearest-neighbour (memcpy per riga, divisione intera) in un buffer chunky alto 240/256, poi c2p di tutto.

## Schermo e doppio buffer

`createHardwareScreen` 0x3fb5d0:
- `BestModeIDA` (gfx −1050, 0x3fb662) con NominalW/H, DesiredW/H, Depth 8, **MonitorID 0x00021000 (PAL) fisso**; poi `FindDisplayInfo`/`GetDisplayInfoData(DTAG_DIMS)` e verifica MaxDepth ≥ 8 e dimensioni nominali.
- `OpenScreenTagList` (0x3fb7a4): SA_Depth 8, SA_DisplayID=risultato, SA_Left/Top 0, SA_Width/Height, SA_Type 0x4F (CUSTOMSCREEN|CUSTOMBITMAP), SA_Quiet 1, SA_ShowTitle 0, SA_Draggable 0, SA_Exclusive 1, SA_AutoScroll 0, SA_BitMap → bitmap statica 0xb25e68.

`loadGFXMode` 0x3fb8da: per ciascuno dei 2 buffer **un solo `AllocRaster(w, 8·h)`** (piani contigui in chip), memset, `InitBitMap(8,w,h)`, Planes[i]=base+i·RASSIZE; 320×<256 portato a 256 righe (PAL). Poi `AllocScreenBuffer` ×2 su bitmap custom (0x3fba28/0x3fba4e), init c2p, finestra backdrop borderless, `ScreenToFront`, `ActivateWindow`.
Flip: c2p nel buffer nascosto → `ChangeScreenBuffer` (0x3fb00a) → toggle indice (0xb25e64). **Nessuna porta SafeToWrite/DispChanged né WaitTOF** nel percorso normale (WaitTOF ×2 solo in chiusura, 0x3fa7ea).

## Palette e GUI 16→8 bit

- Palette gioco: `LoadRGB32` (0x3fac18) solo sull'intervallo dirty.
- Overlay: superficie a 16 bit **RGB565** (dedotto statisticamente: la mappa coincide col colore più vicino in 413/600 campioni RGB565 contro 80/600 RGB555) + LUT 65 536 byte su heap (`this+0x142`). Loop interno `0x3fb1ce`: `move.w (a2)+,d1; move.b (a0,d1.l),(a1)+` (la base LUT viene ricaricata a ogni pixel).
- LUT e palette sono file esterni: `overlay.map` (65 536 righe ASCII, 293 KB, letto con `fscanf("%d")` a 0x3fbe50) e `overlay.pal` (JASC-PAL, 256 colori adattivi, 251 usati).

## Cursore

`SetPointer(win, sprite vuoto 1×16)` (0x3fbac8) nasconde il puntatore OS. Il cursore è **software**: disegnato nel buffer chunky prima del c2p e ripristinato dopo (`0x3faee2`, CopyMem per riga). *(dedotto da src)* ogni movimento del mouse marca lo schermo dirty ⇒ c2p a schermo intero.

## Audio

- Init 0x3b6b2a: `mixer_priority` default 1; `output_rate` limitato a 8000–44 100 (default nel codice 8000; l'ini fornito mette 11025). Campioni per buffer: 8192 dimezzato finché `n·16 > freq·2` ⇒ **1024 a 11025 Hz** (≈93 ms), 4 B/campione.
- `CreateNewProc` (dos −498, 0x3b6e2e) con NP_Name "ScummVM AHI Mixer", **NP_Priority** = priorità, NP_StackSize 32768, NP_Entry 0x3b670c.
- Thread: `CreateMsgPort`, due `CreateIORequest(80)`, `ahir_Version` 4, `OpenDevice("ahi.device", 0)`; due buffer `AllocVec(MEMF_PUBLIC|MEMF_CLEAR)` (non chip). Ciclo: CMD_WRITE, `ahir_Type`=3 (**AHIST_S16S**), Frequency, Volume 0x10000, Position 0x8000, **ahir_Link** alla richiesta pendente, `mixCallback` → `SendIO`, `Wait(CTRL_C | porta)`.
- Chiusura (0x3b6564): `Forbid`; `Signal(thread, SIGBREAKF_CTRL_C)`; `Permit`; poi attesa flag di uscita con `Delay(2)` e timeout 5000 ms. Unici Forbid/Permit fuori dallo startup.
- Mutex OSystem = `SignalSemaphore` (AllocVec 46 + InitSemaphore/Obtain/Release, 0x389a0e–0x389a72).

## Timer

- `timer.device` UNIT_MICROHZ (OpenDevice 0x38a1ee) solo se `high_resolution_timer`; `delayMillis` 0x389918: TR_ADDREQUEST + `DoIO`, altrimenti `Delay((ms+19)/20)`.
- `getMillis` 0x389904 = `clock()*10`; `clock()` 0xaaf990 usa **`DateStamp`** ⇒ risoluzione 20 ms. Nessun `GetSysTime`/`ReadEClock`.

## Set di istruzioni

- Compilato per **68020**: ~11 300 MULS.L/DIVU.L, ~2 900 EXTB.L, bitfield, BSR.L ovunque (sweep lineare).
- **Nessuna FPU**: zero `fmove.d/fmul/fmovem`; le poche decodifiche F-line/MOVE16/CINV sono in zone dati. Virgola mobile via librerie mathieee.

## Lezioni per il nostro port

1. **Budget RAM**: 9,86 MB caricati non entrano in 8 MB fast; selezionare motori/plugin e controllare con `hunk2raw.py --summary`.
2. c2p Kalms a due passate con buffer fast e SMC è una buona base per 020; aggiungere **dirty-rows** (granularità 32 pixel) o confronto col frame precedente: NovaCoder converte 80 KB chip per ogni update.
3. Un unico blocco chip per buffer (piani contigui) + `InitBitMap`; doppio buffer con `ChangeScreenBuffer` ma **usare `dbi_SafeMessage`** (o WaitTOF) prima di riscrivere il buffer appena rilasciato.
4. Modo: BestModeID con verifica DisplayInfo; non fissare il monitor PAL.
5. Cursore: sprite hardware AGA quando possibile; altrimenti c2p solo del rettangolo cursore.
6. Overlay RGB332 elimina LUT e file da 293 KB; caricare la palette 332 con LoadRGB32 al cambio overlay, palette di gioco solo per intervalli dirty.
7. Audio: replicare il doppio buffer con thread a priorità configurabile (NP_Priority), buffer potenza di 2 ~1/16–1/10 s, chiusura CTRL_C + flag con timeout; con audio.device i buffer vanno in **chip**.
8. Tempo: `getMillis` da `ReadEClock`/`GetSysTime`, non `clock()`; `delayMillis` con TR_ADDREQUEST.
9. Mutex reali (SignalSemaphore) tra main e mixer.
10. `-m68020`, soft-float; nessuna allocazione CHIP nei hunk.

## Limiti dell'analisi

- Solo analisi statica, nessuna esecuzione né misura di prestazioni.
- Ghidra (import raw) non crea funzioni raggiunte solo da vtable (es. `updateScreen`); usato objdump; nomi/annotazioni REA sono di sessione (esportate in `/home/user/work/re/novacoder/flat/rea-evidence-ScummVM_AGA_030.json`).
- Censimento LVO euristico (ultimo `movea.l base,a6` entro 48 B); censimento F-line su sweep lineare.
- Formato RGB565 dedotto statisticamente; gestione eventi, CAMD e swap palette overlay non verificati nel binario.
- `src.zip` differisce dal binario (nome/stack/priorità thread, mutex, aspect scaler, tag schermo).
- amitools/hunktool scarta un gruppo RELOC32 ripetuto verso lo stesso hunk (65 535 voci nel hunk 0); `hunk2raw.py` lo gestisce (verificato: 65 535/65 535 siti).
