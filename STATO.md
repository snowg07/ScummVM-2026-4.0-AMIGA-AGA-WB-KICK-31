# Stato del lavoro: ripartire da qui

## Avanzamento (2026-11-27, audio senza scatti, convertitore, dischetti)
- **Audio in un processo separato** (`backends/mixer/amigaaga/amigaaga-mixer.cpp`):
  - processo DOS "ScummVM audio" (priorità 5, stack 32 KB) che attende il segnale di `audio.device` e chiama `refill()`; comandi Sospendi/Riprendi/Esci con conferma; se non parte, resta il polling;
  - buffer da 2048 campioni (`audio_buffer_size`, prima 4096), `amiga_audio_task=false` per il vecchio metodo;
  - dlmalloc con `USE_LOCKS 2` (lock = `SignalSemaphore`), lista dei buffer "lenti" sotto semaforo, log scritto solo dal task principale;
  - **risultati:** 0 underrun in The Black Hole, FT e Dig (prima 69–75 in 240 s con The Black Hole). A/B in parallelo sotto lo stesso carico (2 nuove + 2 vecchie): filmato FT 174/181 s contro 183/171 s, quindi stessa velocità; underrun 0 contro 10.
- **Blocchi di qualche secondo in emulazione:** il watchdog (build di prova, rimosso) ha mostrato il task principale fermo su `SIGF_DOS` (pacchetto DOS) durante un forte I/O dell'host; la release precedente ha gli stessi blocchi negli stessi momenti (3,3–3,7 s). Dipendono dal disco emulato (cartella dell'host), non dal codice.
- **Caccia ai blocchi (`fsuae/hunt.sh`, fuori dal repository):** con `console_debugger` di FS-UAE, se il log si ferma per 40 s entra nel debugger (`Tt`: task e SP, `r`, dump degli stack) e lascia l'emulatore aperto. Risultato (6 turni previsti, 2 blocchi veri al secondo turno, in due emulatori nello stesso secondo, mentre partiva un quinto emulatore):
  - task principale fermo dentro dos.library: `Seek()` su `FT.000` in un caso, `Open()` del log nell'altro (stack mappato sui simboli);
  - `SigWait` 0x100 (`SIGF_DOS`), segnale non ricevuto, porta del processo vuota: la risposta non è mai arrivata, nessuno l'ha "rubata";
  - handler DH0 senza pacchetti in coda, in attesa del segnale 0x2000 (completamento dal lato host di FS-UAE); ripreso con `g`, resta fermo.
  - Conclusione: FS-UAE perde il completamento di un pacchetto del filesystem "cartella dell'host" sotto forte carico dell'host. Non dipende da ScummVM e su un Amiga vero (o con un HDF) non c'è questo percorso. Per le prove lunghe conviene un HDF invece di una cartella.
- **Eccezioni C++ non gestite** (in pratica `std::bad_alloc`; ScummVM è compilato con `-fno-exceptions`, ma `operator new` di libstdc++ lancia comunque): il default `abort()` saltava la exit list e lasciava il processo audio vivo nel codice scaricato, lo schermo aperto e circa 6 MB persi. Ora `std::set_terminate()` passa da `fatalError()`: audio fermato, schermo chiuso, requester "memoria insufficiente", `exit()`. Verificato: dopo l'uscita `avail` mostra 135 KB in uso su 8 MB.
- **Demo di The Dig con 8 MB:** dopo il filmato iniziale chiede 2,4 MB contigui con circa 770 KB liberi e si ferma, anche con la release precedente. Backtrace (log con `--debuglevel=1` quando fallisce un'allocazione oltre 1 MB): `IMuseDigital::diMUSEProcessStreams` → `waveQueryStream` → `loadResource(rtSound)` → `readSoundResource` → `createResource`: la musica della demo è un'unica risorsa `SOUN` da 2,4 MB in `DIG.LA1`, caricata intera. Il gioco completo legge musica e voci dai `.BUN` a blocchi (altro percorso). Soluzione possibile: leggere a pezzi anche queste risorse nel percorso "early" di iMuse.
- **Sottotitoli SMUSH differiti:** `handleTextResource` memorizza il testo (`_deferredTexts`) se il frame è ancora nel buffer del codec; `ensureDst()` lo disegna dopo la copia; i testi dei frame saltati si scartano. Prova: `test/make_tres_san.py` (chunk `TRES` sintetici nella demo di The Dig) e `test/make_nut_font.py` (font NUT 5×7: la demo non ha font e quelli della demo DOS di FT sono in un formato più vecchio, che ScummVM non carica).
- **Avvio da Workbench:** con un'icona progetto (strumento predefinito ScummVM) o un cassetto passato con Shift + doppio clic: `--path=<cassetto> --auto-detect`. Provato in FS-UAE con WB 3.1: disco HDF del convertitore, icona "Gioca", parte la demo di FT.
- **Bug dei percorsi lunghi (filesystem AmigaOS 3), trovato provando l'avvio da Workbench:** `Lock((CONST_STRPTR)lockablePath(_path).c_str(), ...)` passava il `c_str()` di una `String` temporanea. Le macro di `<proto/dos.h>` (`LP2`) copiano l'argomento in una variabile locale di una statement expression, quindi il temporaneo veniva distrutto prima della chiamata a dos.library.
  - Fino a 23 caratteri la stringa sta dentro l'oggetto e sopravvive per caso; oltre sta sullo heap, già liberato: dlmalloc ci scrive i suoi puntatori (primo byte 0) e `Lock()` riceve un nome vuoto, cioè restituisce la directory corrente.
  - Sintomi: con giochi in cassetti dal percorso lungo (per esempio `Full Throttle demo:Full Throttle demo`) l'elenco di `DATA/` o `VIDEO/` restituiva la radice del disco, quindi "Game data not found" o `icons.nut` non trovato, a caso.
  - Corretto con variabili locali con nome (4 punti in `amigaos3-fs.cpp`); verificato su HDF FFS e su cartella dell'host, da Shell e da Workbench.
- **Avvio da Workbench con un cassetto:** si usa l'ultimo argomento (le altre icone selezionate, come un disco, vengono prima); un cassetto passato come genitore + nome viene risolto. Verificato con Shift + doppio clic.
- **Diagnostica:** con `--debuglevel` un'allocazione oltre 1 MB che fallisce scrive nel log gli indirizzi di ritorno.
- **Regressione:** `codec37_asm_test` ok, `run_codec47_test.sh` ok (50 frame).
- **Convertitore** (`convertitore/`, C++17 portabile + Win32):
  - ZIP (anche zip64) o cartella; riconosce il gioco dal file indice, segnala COMI, Humongous, SAN e BUN compressi;
  - tracce ogg/mp3/flac → WAV mono 8 bit 11025 Hz (stb_vorbis, dr_mp3, dr_flac, ricampionamento con finestra di Blackman);
  - `monster.so3/.sog/.sof` di ScummVM Tools → `MONSTER.SOU` originale (VOC 8 bit agli offset originali);
  - edizioni Remastered (contenitori KAPL di DOTT, MI1/MI2 SE, FT): estrazione dei file classici in streaming;
  - uscita: archivio LHA (lh5 scritto da noi, intestazioni livello 1 Amiga) e disco HDF FFS senza RDB con ScummVM incluso, icone `.info` scritte da noi;
  - FFS: i dati dei file ora possono essere spezzati attorno al blocco root (necessario per i dischetti);
  - finestra Win32 con trascinamento, scelta della cartella, caselle LHA/HDF, barra di avanzamento, registro, conversione in un thread; con due argomenti funziona da riga di comando;
  - `ScummVM-AGA-Convertitore.exe` statico (mingw-w64), 5,3 MB con ScummVM-AGA incluso; importa solo DLL di sistema (Vista o successivo).
  - Wine non parte in questa sandbox (il loader va in crash prima di caricare qualsiasi programma): la finestra non è stata provata, solo compilata; il nucleo è lo stesso provato su Linux.
- **Dischetti di installazione** (`installer/installa.c`, `convertitore/src/dist.cpp`):
  - `build.sh` crea `ScummVM-AGA-2026.4.0.lha` con le icone e 5 ADF (volumi `ScummVM-AGA-1`…`5`); i file `ScummVM-AGA.lha.N` uniti sono l'archivio LHA;
  - "Installa" (15 KB, libnix): requester ASL per il cassetto, lettura in streaming delle parti (AmigaDOS chiede da solo il dischetto successivo), decompressione lh5 con CRC, data dei file, `Assign ScummVM:` in `S:User-Startup` con copia di sicurezza;
  - verificato: ADF validi per `xdftool`; installazione sotto vamos uguale bit per bit all'estrazione di lhasa; dischetto rovinato rilevato (CRC); `S:User-Startup` aggiornato senza toccare il resto; in FS-UAE con Workbench 3.1, i 5 dischetti in DF1 e cambio disco: 79 file installati, identici all'archivio.

## Avanzamento (2026-11-27, filmati più veloci)
- **Audio iMuse a 11025 Hz anche nel percorso "early"** (Full Throttle e demo di The Dig), come richiesto:
  - dispatch "a qualsiasi frequenza" (`dispatchProcessDispatchesAnyRate`): conti in frame di uscita, conversione per ogni blocco sorgente;
  - mixer: decimazione 2:1 dei suoni a 22050 Hz (media dei due byte, poi una sola lettura della tabella lineare del volume);
  - SMUSH: i dati SAUD restano a 22050 Hz, ducking della voce con i tempi originali;
  - default `dimuse_sample_rate=11025` sull'Amiga, `22050` per tornare all'originale;
  - verifica: dump dell'uscita di Paula (build di prova) a 22050 e a 11025 Hz, spettri uguali fino a 3,2 kHz e stessa durata (215 s), quindi tono e tempi corretti.
- **Bug corretto:** i filmati della demo di The Dig erano muti (buffer SAUD allocati solo per `GID_FT`); ora si usa `isFTSoundEngine()`.
- **Codec37 in assembly 68020** (`src/engines/scumm/smush/codec37m68k.S`), modi 3 e 4 con e senza FD/FE:
  - la demo di FT usa il modo 3, la demo di The Dig il modo 4 (anche The Dig demo usa codec37, non codec47);
  - verificato bit per bit: `test/codec37_asm_test.cpp` sotto vamos (52 casi casuali, le mutazioni volute vengono rilevate) e, nel gioco, confronto C/asm su 200 frame reali.
- **Copia del fotogramma "lazy":** il frame resta nel buffer del codec (`_frameSrc`, `ensureDst()`), copiato solo se qualcosa ci disegna sopra. Circa +10% di frame decodificati.
- **Codec47** (The Dig completo): riempimenti a long, tabelle dei glifi in ordine nativo; verificato con `test/run_codec47_test.sh` (due compilazioni dello stesso file, flussi sintetici; mancano i `.san` del gioco completo).
- **Routine m68k del port Atari:** attivata `USE_M68K_GFX_ASM` (composizione del testo, da 3,3% a 2,3%).
  - `USE_M68K_COSTUME_ASM` provata e lasciata spenta: con The Black Hole i costumi costano il 6,1% sia in C (-O2) sia in asm.
  - Nei file oggetto hunk le costanti locali dell'assembler diventavano simboli globali in conflitto: `ASFLAGS += -Wa,--strip-local-absolute`.
- **Canali di debug** (`common/debug.cpp`): `isDebugChannelEnabled()` esce subito se nessun canale è mai stato attivato. SCUMM la chiama a ogni `readVar`/`writeVar` e costava circa il 4,6% nei giochi v6 (due ricerche in una HashMap).
- **Mixer:** conversione mono con una moltiplicazione 16×16 per campione invece di due a 32 bit; buffer di Paula scritto a long.
- **Misure** (FS-UAE cycle-exact, A1200 68020 a 14 MHz, 8 MB, KS 3.1 + WB 3.1):
  - demo FT (`DEMO-PTA.SAN`, 909 frame, 10 fps nominali): da circa 3,8 a 5,4 fps decodificati (909 frame in 169,7 s); con il solo audio a 11025 Hz +1%, con la copia lazy circa +15%, il resto dall'asm;
  - demo The Dig (`DEMOFRNT.SAN`, 985 frame, 15 fps nominali, codec37 modo 4): 5,4 fps con l'audio (985 frame in 181,9 s); 4,5 con il codec in C, 4,6 prima ma senza audio;
  - nota: con più emulatori e build in parallelo l'I/O del disco emulato (directory dell'host) rallenta un po' in tempo emulato; i confronti sono fatti a parità di carico.
  - The Black Hole (v6): conversione audio dal 6,5% al 3%; gli underrun audio a parità di tempo emulato sono quelli della versione precedente (69 contro 75 a 240 s, nelle scene che ridisegnano molto).
  - Gli underrun dipendono anche dall'I/O del disco emulato, che col carico dell'host cambia in tempo emulato: vanno confrontati sullo stesso intervallo e senza altri processi.
  - `opcheck` pulito per i due eseguibili.
  - Profilo FT ora: codec37 asm 14%, mixer iMuse 9%, c2p 7%, `memcpy` 7%, `copyRectToScreen` 7%, conversione audio di ScummVM 6%, buffer Paula 5%.
- **`tools/opcheck.py`:** riconosce anche le tabelle di puntatori al codice (anche dentro tabelle di struct, come in `Graphics::getFastBlitFunc()`), che nella nuova build davano due falsi positivi; il test con un eseguibile compilato per FPU segnala ancora le istruzioni FPU vere.
- **Pacchetto:** `dist/ScummVM-AGA-2026.4.0.lha` rigenerato da zero con `build.sh` (SHA-256 `984a63a4…21ef49`, 3,9 MB) e provato in emulazione: demo FT 909 frame in 171,1 s, demo The Dig 985 frame in 181,3 s, The Black Hole con `ScummVM` (attori e testi corretti).
- **Possibili passi successivi:**
  - sottotitoli dei filmati disegnati solo sui frame mostrati (oggi forzano la copia del frame);
  - buffer audio più lungo per le scene v6 che ridisegnano molto (update fino a 470 ms, il buffer è di 370 ms);
  - codec47 in asm, quando ci saranno i `.san` del Dig completo per verificarlo;
  - test su hardware reale.

## Avanzamento (2026-11-27, Full Throttle e The Dig)
- **Nuovo eseguibile `ScummVM-v7`** (SCUMM v0–v7) accanto a `ScummVM` (v0–v6). `build.sh` compila entrambi e mette i sorgenti in `Sorgenti/` nel `.lha` (GPL).
- **Memoria per A1200 con 8 MB:**
  - `-Os` con elenco di file caldi a `-O2`: v7 da 5,15 a 3,94 MB;
  - Rebel Assault escluso (`DISABLE_SCUMM_REBEL`): −0,38 MB;
  - cache risorse v7 = un quarto della memoria libera (`amiga_resource_cache`);
  - buffer SAUD solo per FT;
  - crossfade iMuse dimezzati;
  - buffer audio grandi in Chip RAM (`amigaSlowAlloc`).
  - Senza questi interventi FT andava in `std::bad_alloc`.
- **Velocità:**
  - c2p differenziale (tile confrontate durante la copia);
  - `memcpy`/`memset` per 68020: libnix usava `CopyMem`, il 15% nei filmati;
  - salto dei frame SMUSH corretto e rivisto;
  - nomi delle funzioni exec nel profiler (`--lvo`).
- **Misure** (FS-UAE cycle-exact, A1200 68020 a 14 MHz, 8 MB, KS 3.1 + WB 3.1):
  - demo FT: filmato decodificato a circa 4–4,5 fps su 10, mostrati circa 1 fps, pochi underrun; memoria stabile (circa 0,7 MB Fast e 0,46 MB Chip liberi);
  - demo The Dig: circa 4,6 fps su 12; memoria stabile;
  - gioco v6 OK anche con `ScummVM-v7`.
  - Profilo dei filmati su 020: codec37 23%, audio iMuse 22 kHz + mixer circa 27%, copia del frame 10%.
  - 030/50: in modalità "fast" del CPU il filmato va a piena velocità (10 fps, nessun salto); la misura cycle-exact del 030 in FS-UAE non è affidabile.
- **Possibili passi successivi:**
  - iMuse a 11025 Hz anche nel percorso "early" di FT e della demo Dig: circa −13% di CPU;
  - codec37/47 in asm 68020;
  - evitare la copia del frame nel codec.

## Consegna (2026-11-27)
- **Pacchetto:** `dist/ScummVM-AGA-2026.4.0.lha` (2,4 MB, SHA-256 `e2c683fc…d2d8`), generato da `build.sh` partendo da zero (zip ufficiale, overlay e patch).
  - Il pacchetto è stato verificato in emulazione con il gioco.
- **Verifiche:**
  - `tools/opcheck.py` è pulito;
  - REA/Ghidra conferma che i 4 falsi positivi sono dati (`docs/VERIFICA-REA.md`).
- **Testato in FS-UAE** (KS 3.1 + WB 3.1, A1200 68020 a 14 MHz, 8 MB Fast):
  - launcher;
  - menu di ScummVM in gioco (Ctrl+F5);
  - tastiera e clic del mouse;
  - gioco SCUMM v6 con tracce WAV.
- **Da fare:**
  - test su hardware reale;
  - eventuale ottimizzazione del parsing del tema della GUI (prima apertura del menu circa 25 s);
  - MIDI esterno via camd (opzionale);
  - icona Workbench.

## Avanzamento (2026-11-27)
- **Primo gioco funzionante in emulazione su Kickstart 3.1 vera + Workbench 3.1** (A1200, 68020 a 14 MHz, AGA, 8 MB Fast).
  - Il "DOTT di riferimento" dell'utente è in realtà *The Black Hole – Oltre l'orizzonte degli eventi*, gioco italiano su motore SCUMM v6.
  - Funzionano: logo ScummVM (overlay RGB332), titolo, scene introduttive con testo e sprite a 256 colori.
- **Bug della Kickstart 3.1 trovato con analisi della ROM.** In `mathieeesingbas.library` V40 la tabella dei vettori senza FPU fa puntare `IEEESPMul`/`IEEESPDiv` dentro la tabella stessa, causando guru 8000000B (line-F) su A1200 senza FPU.
  - Soluzione: `amigaaga-mathfix` con routine IEEE-754 software, verificate bit per bit su 8 milioni di casi (`test/run_sfmath_test.sh`), installate con SetFunction e ripristinate all'uscita.
- **Avvio:**
  - lo splash non istanzia più la GUI (patch `engines/engine.cpp`, `GuiManager::hasInstance()`);
  - primo frame a circa 7,5 s.
- **Grafica:**
  - griglia di tile sporchi 32×8 al posto della lista di rettangoli, che non va mai in overflow;
  - c2p in assembly 68020 (`amigaaga-c2p-020.S`, verificato sotto vamos con `test/c2p_asm_test.cpp`);
  - conversione diretta dal buffer di gioco: un frame pieno costa circa 105 ms di c2p e 5 ms di compose (prima 155 + 21).
- **Audio:**
  - buffer da 4096 campioni (circa 370 ms) e polling audio durante il c2p: underrun da 57 a 6 (restano solo nei caricamenti);
  - frequenza nominale al mixer per evitare il ricampionamento.
- **Profiler:** il controllo dei frame su KS 3.1 è più rigoroso (PC pari, SR utente).

## Avanzamento (2026-11-26, notte)
- **Avvio del gioco da 105 s a 3,6 s.** Cause trovate con il profiler statistico (`amigaaga-profiler`, `--debuglevel=4`, `tools/profile.py`):
  1. scalatura dei font BDF in floating point software → default `gui_disable_fixed_font_scaling`;
  2. malloc di libnix su `Allocate()` di exec (54% del tempo) → **dlmalloc** con segmenti `AllocMem`, liberati all'uscita;
  3. tema GUI caricato alla creazione del motore → `-DDISABLE_HELP` (menu creato solo quando serve), più `hashit_lower` senza `tolower()`.
- **Schermo:**
  - si disegna nella bitmap reale dello schermo (AROS ignora `SA_BitMap`);
  - `ScreenToFront` al primo frame;
  - `SetChipRev(SETCHIPREV_BEST)` se manca SetPatch.
- **Verificato con Kickstart 3.1 vera:** schermo AGA a 256 colori corretto (`test/agatest.cpp`), con il nostro c2p.
- **Limiti trovati:**
  - la ROM AROS non visualizza schermi AGA con più di 5 piani;
  - le librerie `mathieee` di AROS non funzionano su KS 3.1.
  - Servono quelle di Workbench 3.x in `LIBS:`: requisito standard, lo aveva anche il port di NovaCoder.
- **Tracce audio CD:** `tools/ogg2wav.sh` (ffmpeg) converte `trackNN.ogg` in `trackNN.wav`, letti senza decoder.
- **Prossimo:**
  - test di DOTT su KS 3.1 + Workbench 3.1;
  - init SCUMM (circa 21 s);
  - prestazioni;
  - pacchetto.

## Avanzamento (2026-11-26)
- **Fatto:**
  - analisi REA del port NovaCoder → `docs/RE-ScummVM_AGA_030.md`, con `tools/hunk2raw.py`;
  - patch del core e di configure → `patches/`;
  - backend `amigaaga` completo → `src/`: schermo AGA + c2p C, overlay RGB332, cursore software, input IDCMP, audio.device Paula, timer.device, filesystem OS3;
  - c2p verificato sull'host (`test/run_c2p_test.sh`).
- **Build:**
  - eseguibile hunk da 4,85 MB dopo lo strip (codice 4,43 MB), nessun hunk forzato in Chip RAM; il port di NovaCoder in memoria occupa 9,86 MB;
  - script riproducibili `toolchain.sh` e `build.sh`.
- **Test con vamos (68020):**
  - `--version` → "ScummVM 2026.4.0";
  - `--list-engines` → `scumm`;
  - `--detect` sui dati DOTT dell'utente → `scumm:tentacle`, percorso `Games:dott-user/`.
- **Prossimo:**
  - test grafico, audio e input in FS-UAE (A1200, 8 MB Fast);
  - c2p in assembly e doppio buffer;
  - verifica opcode con REA;
  - pacchetto `.lha`.


Lavoro sospeso su richiesta dell'utente il 2026-11-20. Il piano approvato è in `PIANO.md`.

## Fatto
- Versione scelta: ScummVM **2026.4.0** (`https://downloads.scummvm.org/frs/scummvm/2026.4.0/scummvm-2026.4.0.zip`).
- Target concordato: A1200 con 68EC020 a 14 MHz, AGA, OS 3.1+ e **8 MB di Fast RAM**. 8 MB è anche il massimo indirizzabile da un 020 con espansione trapdoor (bus a 24 bit).
- Gioco obiettivo: **Day of the Tentacle**, quindi build con il solo motore SCUMM v0–v6.
- Toolchain: immagine `amigadev/crosstools:m68k-amigaos`, con GCC 16.2.1, NDK 3.2, libnix/clib2, amitools.
  - Si estrae senza eseguire container (`docker pull` → `docker save` → `tar`); i binari girano direttamente su Ubuntu 24.04.
  - Prima va avviato il demone con `dockerd &`.
- amitools (vamos, hunktool) si installa in un virtualenv: `python3 -m venv venv && venv/bin/pip install amitools`.
- Dati di test DOTT dell'utente (`TENTACLE.000` da 3417 byte, `TENTACLE.001` da 5.5 MB):
  - indice SCUMM v6 valido, 44 stanze;
  - l'MD5 `8f1e6b981a097629bcd78ac4a8e76aa0` non è nella tabella di ScummVM;
  - **non vanno committati**: vanno ricaricati nella prossima sessione.
- Demo ufficiale di confronto: `https://downloads.scummvm.org/frs/demos/scumm/dott-dos-ni-demo-en.zip`.
- Riferimento per l'analisi REA: `https://aminet.net/game/misc/ScummVM_AGA_030.lha` (NovaCoder, ScummVM 1.6.0, 68020+).
  - REA accetta m68k solo come `raw-binary`, quindi serve `tools/hunk2raw.py`, ancora da scrivere.

## Correzioni emerse dalla revisione del progetto (da applicare)
1. **Filtro Paula.** `audio/mods/paula.cpp:124-155` usa float per ogni campione: troppo pesante in soft-float. In `audio/mods/paula.h:56` usare `kFilterModeNone` su m68k senza FPU.
2. **Avvio da Workbench.** libnix passa `argc=0, argv=WBenchMsg`, mentre `base/commandLine.cpp:646` legge `argv[0]`. `main()` deve costruire un argv finto.
3. **Conflitto `KEYCODE_LESS`.** È definito anche dall'NDK 3.2: estendere la guardia in `common/keyboard.h:27` con `__amigaos3__`.
   - Includere `proto/*` (macro `Read`, `Lock`, `Wait`…) solo nei `.cpp` del backend, dopo gli header ScummVM.
4. **Altre guardie `__amigaos3__`:**
   - `common/path.cpp:1243` (percorsi `DH0:`);
   - `base/version.cpp:58` (cookie `$VER:`);
   - `backends/midi/camd.cpp` e `base/plugins.cpp:127`, per MIDI esterno opzionale.
5. **Configure.**
   - Host `m68k-amigaos*` → `_host_os=amigaos3`, `_host_alias=$_host`.
   - Rami `amigaos3)` posti **prima** dei casi `amigaos*` (circa 3012, 7413, 7849).
   - Blocco cross-compile copiato da Atari (circa 3907-3979) con `_backend=amigaaga` e `_port_mk`.
   - `amigaaga)` nel case dei backend (circa 4264).
   - Blocco in `backends/module.mk` (circa 431).
   - Flag `-m68020 -msoft-float -mcrt=nix20` nelle variabili d'ambiente `CXXFLAGS`/`LDFLAGS`/`ASFLAGS`.
6. **Overlay.** Va bene 1 byte RGB332 a 320×200: `ThemeEngine` accetta 1 bpp e la GUI ha 320×200 come minimo. Si può usare un unico schermo PAL 320×256.
7. **Mutex.** Usare `SignalSemaphore` (economico, permette un task mixer in futuro).
   - `update()` va chiamato da `pollEvent`, `delayMillis` e `updateScreen`.
   - `delayMillis` deve fare `Wait()` sui segnali, non busy-wait.
8. **Filesystem.** In `morphos-fs.cpp`, `listVolumes` chiama `Lock()` mentre tiene `LockDosList`: su OS3 può andare in deadlock. Copiare i nomi, sbloccare, poi fare `Lock`.
9. **Audio stereo.** Per sincronizzare i canali sinistro e destro: `CMD_STOP` su entrambi, accodare le `CMD_WRITE`, poi `CMD_START` con entrambi i bit di unità. Buffer di circa 2×250 ms.
10. **Grafica.** Partire a buffer singolo (c2p dopo `WaitTOF`), poi doppio buffer.
    - Non portare le varianti c2p Atari che usano SP come registro (`atari-c2p-asm.S:254,455`).
11. **Musica di DOTT.** Con OPL disattivato non c'è musica di default. Opzioni: MIDI esterno via camd, oppure MAME OPL per 030/060. Default consigliato `music_driver=null`.
12. **Stack.** Usare `StackSwap()` in `main()`, almeno 320 KB, oppure `__stack` con `-Wl,-u,___stkswap`.
    - Al quit e al fatalError chiudere esplicitamente schermo, Chip RAM e canali audio.

## Prossimi passi
Seguire `PIANO.md` dalla fase 1 (analisi REA) e dalla fase 2 (patch di configure e scheletro che compila), poi le fasi 3–10.
