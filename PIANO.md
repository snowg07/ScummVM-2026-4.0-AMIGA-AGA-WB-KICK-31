# ScummVM 2026.4.0 "AGA" per Amiga 1200 — piano

## Contesto
- Richiesta: usare REA per ottenere una versione di "ScummVM 4.0" che giri, e faccia girare giochi, su un Amiga 1200 AGA standard. Gioco obiettivo indicato dall'utente: **Day of the Tentacle**.
- "4.0" = ScummVM **2026.4.0** (numerazione per anno). Il sorgente indicato dall'utente è già scompattato in `/home/user/work/src/scummvm-2026.4.0`.
- **Target concordato:** A1200 con 68EC020 a 14 MHz, AGA, Kickstart/OS 3.1+ e **8 MB di Fast RAM**. Un 2 MB di serie non basta: l'eseguibile da solo supera la RAM. Il codice sarà 68020 senza FPU, quindi gira anche su 030/040/060. Niente RTG, niente AHI obbligatorio.
- ScummVM non ha un port per AmigaOS 3/m68k: esistono solo OS4/MorphOS (PPC) e Atari (m68k, nativo).
  - Riferimento esistente: "ScummVM_AGA_030" di NovaCoder (Aminet `game/misc`, ScummVM 1.6.0, 68020+, AHI). È solo binario, quindi è il bersaglio naturale per REA.
- **Ruolo di REA:** ScummVM è open source, quindi REA non serve a "decompilare ScummVM". Serve a due cose:
  1. capire come il port AGA_030 esistente risolve c2p, schermo, audio e GUI su 68020;
  2. verificare che il nostro eseguibile non contenga istruzioni FPU, MMU o 040+ e sia davvero compatibile con un 68020.

## Risultato atteso
- `ScummVM` (eseguibile hunk AmigaOS) con il solo motore **SCUMM v0–v6**: DOTT, Monkey 1/2, Indy 3/4, Loom, Zak, Maniac, Sam & Max.
  - Esclusi: scumm_7_8, Humongous (HE), highres, 16bit, codec compressi, cloud, TTS, traduzioni.
- Archivio `.lha` con readme in italiano: requisiti, installazione, consigli di prestazioni.
- Sorgenti del port nel repo `Esperimenti`, con script di build riproducibile e note REA.

## Struttura nel repo (branch `amiga-scummvm`)
```
amiga-scummvm/
  README.md                      requisiti, build, test, limiti
  build.sh                       scarica zip 2026.4.0, applica overlay+patch, configura, compila, crea .lha
  toolchain.sh                   estrae l'immagine amigadev/crosstools:m68k-amigaos (docker save, senza docker run)
  patches/configure.patch        host m68k-amigaos + --backend=amigaaga
  patches/core.patch             piccoli ritocchi core, se servono (guardie #ifdef)
  overlay/backends/platform/amigaaga/   osystem_amigaaga.{h,cpp}, module.mk, amigaaga.mk
  overlay/backends/graphics/amigaaga/   amigaaga-graphics.{h,cpp}, c2p-c.cpp, c2p-020.S
  overlay/backends/mixer/amigaaga/      amigaaga-mixer.{h,cpp}
  overlay/backends/events/amigaaga/     amigaaga-events.{h,cpp}
  overlay/backends/fs/amigaos3/         amigaos3-fs.{h,cpp}, amigaos3-fs-factory.{h,cpp}
  tools/hunk2raw.py              hunk Amiga → immagine piatta rilocata + mappa hunk (per REA)
  tools/opcheck.py               scansione opcode vietati (FPU/MMU/040+)
  test/                          test c2p host, script vamos, config FS-UAE
  docs/RE-ScummVM_AGA_030.md     risultati dell'analisi REA
  dist/ScummVM-AGA-2026.4.0.lha  pacchetto finale
```
Il file `a.out` lasciato da un agente di esplorazione nella root del repo va eliminato, non committato.

## Fasi

### 0. Toolchain e base di build
- Toolchain: GCC 16.2 `m68k-amigaos`, NDK 3.2, libnix. Già estratta in `/home/user/work/img/root/opt/m68k-amigaos`; gira direttamente sull'host.
- `toolchain.sh` rende riproducibile l'estrazione: `docker pull` + `docker save` + `tar`, mai `docker run`.
- Flag: `-m68020 -msoft-float -mcrt=nix20 -O2 -fomit-frame-pointer -fno-exceptions`. RTTI resta attivo perché il core usa `dynamic_cast`.

### 1. REA: analisi del port di riferimento (time-box circa 1 ora)
1. Scaricare `game/misc/ScummVM_AGA_030.lha` da Aminet ed estrarlo con `lha` della toolchain in una cartella dedicata. È un dato non fidato.
2. Ispezionare l'eseguibile:
   - `hunktool` (amitools) o `tools/hunk2raw.py`: elenco hunk, flag CHIP/FAST, simboli;
   - generare un'immagine piatta rilocata (base `0x00200000`).
3. `open_binary` con `format: raw-binary`, `architecture: m68k`, `entry_point: 0x00200000`. Poi `search_bytes`, `procedure_pseudo_code` e `xrefs` per:
   - **c2p**: costanti merge-network `0x00FF00FF`, `0x0F0F0F0F`, `0x33333333`, `0x55555555`; uso di `WriteChunkyPixels`/`WritePixelArray8`; `Forbid`/`Permit`;
   - **schermo**: chiamate LVO di intuition (`OpenScreenTagList` -612) e i tag usati (modo, PAL, profondità, doppio buffer);
   - **audio**: AHI e frequenza;
   - **GUI 16→8 bit**: tabelle di conversione o palette fissa;
   - **timer** e **assenza di istruzioni FPU**.
4. Annotare le funzioni chiave in REA e scrivere `docs/RE-ScummVM_AGA_030.md`: scelte riusabili ed evidenze, senza copiare codice.
5. `close_binary`.

### 2. Configure e scheletro (build "null" compilabile)
- `configure.patch`:
  - nuovo ramo host `m68k-amigaos*` con `_host_os` che non combacia con i casi `amigaos*` OS4/PPC (`-mlongcall`, `AMIGAOS=1`, plugin, `-flto`, dialog), con `_host_alias` per ar/ranlib/strip/strings;
  - nuovo `--backend=amigaaga` modellato sul ramo atari (circa riga 4281): `-DAMIGAAGA -DSCUMM_OPTIMISED_CODE -DDISABLE_DOSBOX_OPL -DDISABLE_FANCY_THEMES`, release `-DNDEBUG -DREDUCE_MEMORY_USAGE`, codec/scaler off, `_port_mk=backends/platform/amigaaga/amigaaga.mk`.
- Comando di configure:
  ```
  --host=m68k-amigaos --backend=amigaaga --enable-release --disable-all-engines --enable-engine=scumm
  --disable-highres --disable-16bit --disable-mt32emu --disable-fluidsynth --disable-translation
  --disable-detection-full --disable-cloud --disable-libcurl --disable-sdlnet --disable-tts --disable-bink
  --disable-png --disable-jpeg --disable-gif --disable-freetype2 --disable-mad --disable-vorbis
  --disable-flac --disable-theoradec --disable-mpeg2 --disable-faad --opengl-mode=none
  ```
- Primo traguardo: link riuscito di un OSystem minimale basato su `backends/platform/null/null.cpp`, più la fs OS3.
- **Smoke test con vamos** (amitools da PyPI, CPU 68020): `--version`, `--list-engines`, `--detect --path=<demo DOTT>`. Funziona perché `processSettings` (`base/main.cpp:543`) gira prima di `initBackend()` (`:579`).

### 3. Filesystem OS3 — `backends/fs/amigaos3`
- Port di `backends/fs/morphos/morphos-fs.cpp`, che usa già le chiamate dos.library v36 (Lock/Examine/ExNext/NameFromLock/ParentDir/LockDosList); più la factory.
- File aperti con `StdioStream` (libnix) e buffer `setvbuf` ampio per velocità.
- Config `PROGDIR:scummvm.ini`; salvataggi `PROGDIR:saves` tramite `DefaultSaveFileManager`.

### 4. OSystem `amigaaga`
- Modello Atari: `ModularMixerBackend + ModularGraphicsBackend`, mutex nullo, design single-thread a polling. `update()` = `DefaultTimerManager::checkTimers()` + refill audio, chiamato da `pollEvent` e `delayMillis`.
- `getMillis` con timer.device (`GetSysTime`/`ReadEClock`). `delayMillis` attende su timer.device a fette brevi, senza busy-wait, e chiama `update()`.
- Stack: almeno 300 KB tramite `StackSwap` nel `main()`, perché il riferimento richiede 300000.
- Avvio da Shell e da Workbench (libnix gestisce WBStartup). Log su `PROGDIR:scummvm.log`.

### 5. Grafica AGA — `backends/graphics/amigaaga`
- Schermo intuition custom 320×200 (PAL centrato) LORES a 8 bitplane, finestra backdrop senza bordi per IDCMP, puntatore di sistema nascosto.
- Buffer chunky in Fast RAM; bitplane in Chip RAM. **c2p a dirty-rect**:
  1. prima versione in C (riferimento, testata sull'host contro un c2p pixel-per-pixel);
  2. poi versione asm 68020 derivata dalla merge network Atari (`backends/graphics/atari/atari-c2p-asm.S`), con uscita a bitplane separati e senza usare SP come registro.
- Doppio buffer con `AllocDBufInfo`/`ChangeVPBitMap`; palette con `LoadRGB32`; `setShakePos` via offset.
- Cursore software composto nel buffer chunky, con dirty-rect vecchio e nuovo.
- **Overlay GUI 1 byte RGB332** 320×200 con palette fissa, come Atari lite. Va bene perché `ThemeEngine` supporta 1 bpp e il minimo è 320×200 (`gui/gui-manager.cpp:134`). Nel menu in gioco lo sfondo è il gioco convertito in RGB332.

### 6. Input — `backends/events/amigaaga`
- IDCMP `RAWKEY`/`MOUSEMOVE` (`REPORTMOUSE`)/`MOUSEBUTTONS` (`RMBTRAP`).
- Tabella rawkey → `Common::KeyCode` più `MapRawKey` per i caratteri; `makeKeyboardRepeatingEventSource`.
- Coordinate del mouse 1:1 con lo schermo di gioco. Tasto F5 per il menu ScummVM.

### 7. Audio Paula — `backends/mixer/amigaaga`
- audio.device: due canali (sinistro e destro) con lo stesso buffer mono, cioè suono centrato.
- Due richieste `CMD_WRITE` accodate (doppio buffer in Chip RAM), periodo = clock PAL/NTSC ÷ frequenza.
- Frequenza default 11025 Hz, configurabile con `output_rate`.
- `MixerImpl` a 32 bit → clamp a 8 bit con segno, come `_downsample` in `backends/mixer/atari/atari-mixer.cpp`; refill a polling in `update()`.
- **Musica di DOTT:** iMuse vuole AdLib/MIDI. L'emulazione OPL su 020 a 14 MHz è troppo pesante, quindi di default musica off e solo voci/effetti digitali (DOTT CD: `MONSTER.SOU` non compresso).
  - MAME OPL resta compilato come opzione per 030/060.
  - Il supporto MIDI esterno via camd.library, adattando `backends/midi/camd.cpp`, è un'estensione opzionale finale.

### 8. Ottimizzazioni 68020
- Abilitare `USE_M68K_COSTUME_ASM` e `USE_M68K_GFX_ASM` (asm SCUMM esistente, `engines/scumm/m68k/*.S`, `gfxM68K.S`), verificando la sintassi con il gas di bebbo e il prefisso `_`.
- Misurare in FS-UAE in modalità A1200 cycle-exact e ottimizzare c2p e mixer dove serve.

### 9. Verifica
- **Dati di test:**
  - `tentacle.000`/`tentacle.001` caricati dall'utente:
    - è un indice SCUMM v6 valido (RNAM/MAXS/DROO…, 44 stanze; `.001` = LECF da 5.5 MB);
    - l'MD5 `8f1e6b98…` non è nella tabella `engines/scumm/scumm-md5.h`, quindi probabilmente è una demo o una variante: ScummVM segnalerà "MD5 sconosciuto" ma deve avviarlo.
    - Si copiano in `/home/user/work/testdata/dott-user/` (fuori dal repo) e **non vanno mai committati** perché sono dati di gioco protetti.
  - In aggiunta, la demo non interattiva ufficiale come secondo set.
- **Host:** test unitario c2p C vs riferimento.
- **vamos (68020):**
  - `--version`, `--list-engines`, `--detect` sul demo DOTT (`downloads.scummvm.org/frs/demos/scumm/dott-dos-ni-demo-en.zip`);
  - test dell'asm c2p contro il C eseguito sotto emulazione 68020.
- **FS-UAE 3.2.35** (deb Ubuntu) sotto Xvfb:
  - config A1200: 68020 14 MHz, AGA, 2 MB Chip + 8 MB Fast, ROM AROS integrata o Kickstart 3.x fornita dall'utente;
  - HD mappato con ScummVM e il demo DOTT, `startup-sequence` che lo avvia;
  - screenshot di launcher e demo in esecuzione, misura FPS e verifica dell'audio (registrazione WAV di FS-UAE).
- **REA sul nostro binario:**
  - `hunk2raw.py` → `open_binary` raw m68k / rizin;
  - `opcheck.py`: nessun opcode F-line FPU, nessun `MOVE16`/`CINV`/`CPUSH`/`PMOVE`/`MOVEC` non permesso;
  - dimensioni degli hunk, solo bitplane e audio in Chip RAM.
- **Memoria:** in FS-UAE con 8 MB Fast controllare la RAM libera durante il demo con `avail`.

### 10. Consegna
- Commit e push sul branch `amiga-scummvm`: sorgenti, script, docs, `.lha`. Nessuna PR salvo richiesta.
- Report finale all'utente:
  - requisiti reali;
  - cosa funziona, cosa è stato verificato in emulazione e cosa resta da provare su hardware vero;
  - limiti: niente musica AdLib su 020, niente audio compresso, solo motore SCUMM.

## Rischi principali
- **Prestazioni di DOTT su 020 a 14 MHz.** Probabilmente giocabile ma lento nelle scene piene.
  - Mitigazioni: c2p dirty-rect asm, 11 kHz mono, asm SCUMM.
  - Se insufficiente, documento il 030 come consigliato.
- **ROM AROS in FS-UAE.** Possibili incompatibilità; in quel caso serve una Kickstart 3.x dell'utente oppure la prova su hardware reale.
- **Dimensione dell'eseguibile.** Stima 3–4 MB con il solo SCUMM: con 8 MB Fast c'è margine, da verificare.
