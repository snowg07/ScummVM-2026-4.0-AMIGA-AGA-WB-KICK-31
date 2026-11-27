# ScummVM 2026.4.0 per Amiga AGA (AmigaOS 3.x, 68020)

Port **non ufficiale** di ScummVM 2026.4.0 per Amiga 1200 e altri Amiga AGA. Non usa scheda grafica (RTG), SDL né AHI:
- schermo Intuition a 256 colori con conversione chunky-to-planar (c2p) in assembly 68020, solo per le zone cambiate;
- audio diretto su Paula tramite `audio.device`;
- input da IDCMP;
- filesystem basato su dos.library.

Nove eseguibili nello stesso pacchetto, ognuno con un gruppo di motori di ScummVM: tutti insieme non starebbero in 8 MB di Fast RAM (il nucleo comune vale circa 2,35 MB in ogni eseguibile). L'elenco sta in [`varianti.txt`](varianti.txt).

| Eseguibile | Motori | Giochi | Dimensione |
|---|---|---|---|
| `ScummVM` | SCUMM v0–v6 | da Maniac Mansion a Day of the Tentacle e Sam & Max | 3,7 MB |
| `ScummVM-v7` | SCUMM v0–v7 | in più **Full Throttle** e **The Dig** (filmati SMUSH, iMuse Digital) | 3,9 MB |
| `ScummVM-Sierra` | sci, agi, dgds | King's Quest, Space Quest, Leisure Suit Larry, Police Quest, Quest for Glory, Laura Bow, EcoQuest (AGI e SCI fino a SCI1.1); Rise of the Dragon, Heart of China, Willy Beamish | 4,1 MB |
| `ScummVM-Fantasy` | kyra, agos, saga, queen | Legend of Kyrandia 1–3, Simon the Sorcerer 1–2, Elvira 1–2, Waxworks, Inherit the Earth, Flight of the Amazon Queen | 4,0 MB |
| `ScummVM-Europa` | gob, parallaction, cine, teenagent, drascula, cruise | Gobliiins 1–3, Ween, Bargon Attack, Future Wars, Operation Stealth, Cruise for a Corpse, Nippon Safes, Teen Agent, Drascula | 4,0 MB |
| `ScummVM-Varie` | sky, lure, dreamweb, chewy, hugo, tucker, voyeur, lab, made, draci, cge, cge2 | Beneath a Steel Sky, Lure of the Temptress, DreamWeb, Chewy, Hugo 1–3, Bud Tucker, Voyeur, Labyrinth of Time, Return to Zork, Dračí Historie, Soltys, Sfinx | 3,8 MB |
| `ScummVM-Anni90` | sherlock, access, tinsel, illusions | Serrated Scalpel, Amazon: Guardians of Eden, Martian Memorandum, Discworld, Duckman | 3,8 MB |
| `ScummVM-Ringworld` | tsage | Ringworld, Return to Ringworld, Blue Force | 4,0 MB |
| `ScummVM-MADS` | mads | Rex Nebular, Dragonsphere, Return of the Phantom | 4,4 MB |

Esclusi perché richiedono più di 320 pixel di larghezza, 16 bit o il 3D: i giochi SCI32 (Gabriel Knight, Phantasmagoria, King's Quest 7, ...), The Feeble Files, I Have No Mouth, Discworld 2, Broken Sword, The Neverhood, Toonstruck, i giochi Humongous e The Curse of Monkey Island (v8). Esclusi anche Rebel Assault e i giochi di ruolo Lands of Lore ed Eye of the Beholder.

Provati in FS-UAE (A1200 68020 a 14 MHz, 8 MB Fast, Kickstart 3.1) con i dischi HDF del Convertitore, 40 giochi gratuiti e demo di scummvm.org: tutti i nove eseguibili avviano i loro giochi; musica Paula delle versioni Amiga (Simon, Elvira, Future Wars, Operation Stealth, Gobliiins, Queen), PCjr per AGI e SCI, voci ed effetti digitali dove ci sono. L'elenco con i risultati è nella sezione STATO del LEGGIMI.

Istruzioni per l'utente finale (in italiano, in ISO-8859-1 nel pacchetto): [`dist-files/LEGGIMI.txt`](dist-files/LEGGIMI.txt).

Per preparare i giochi c'è il **Convertitore** per Windows ([`convertitore/`](convertitore/README.md)): da uno ZIP con il gioco riconosce il gioco (circa 3300 versioni dalle tabelle di ScummVM), sceglie l'eseguibile giusto e crea un archivio LHA o un disco HDF per WinUAE con quell'eseguibile già dentro. Converte anche le tracce audio, l'audio di ScummVM Tools (SCUMM e Flight of the Amazon Queen) e i file delle edizioni Remastered, e rifiuta con il motivo i giochi che non possono girare.

## Download
I file pronti sono nella pagina **Releases** del repository:
- `ScummVM-AGA-2026.4.0.lha`: il pacchetto completo (tutti gli eseguibili) con le icone del Workbench;
- `ScummVM-AGA-2026.4.0-ADF.zip`: 5 dischetti da 880 KB con l'installatore per il disco rigido (ScummVM e ScummVM-v7);
- `ScummVM-AGA-2026.4.0-<gruppo>-ADF.zip`: i dischetti aggiuntivi di ogni altro eseguibile (Sierra 3, Fantasy 5, Europa 3, Varie 3, Anni90 3, Ringworld 3, MADS 3), da installare dopo quelli di base con lo stesso programma Installa;
- `ScummVM-AGA-Convertitore.exe`: il Convertitore per Windows (un solo file, niente da installare).

## Requisiti
- A1200, A4000 o CD32 con chipset AGA.
- CPU 68020 o superiore, FPU non necessaria.
- **8 MB di Fast RAM.**
- Kickstart 3.1+ e Workbench 3.x, con `mathieeedoubbas`, `mathieeedoubtrans` e `mathieeesingtrans` in `LIBS:`.
- Full Throttle gira già su A1200 68020 a 14 MHz con 8 MB, ma con filmati molto lenti. La demo di The Dig con 8 MB si ferma per memoria insufficiente dopo il filmato iniziale: la sua musica è un'unica risorsa da 2,4 MB (il gioco completo la legge a pezzi dai `.BUN`, non provato). Consigliato un 68030 con almeno 16 MB.

## Struttura
| Percorso | Contenuto |
|---|---|
| `src/backends/platform/amigaaga/` | OSystem, `main()`, timer.device, mutex `SignalSemaphore`, dlmalloc, buffer "lenti" in Chip RAM, `memcpy`/`memset` per 68020, profiler, fix della ROM matematica; `amigaaga-gamedefaults.cpp`: dispositivo musicale per motore (PCjr, PC speaker, driver Amiga) e grafica SCI a 320 pixel |
| `varianti.txt` | gli eseguibili: cartella di build, nome, set di dischetti, motori, file di `data/`, descrizione |
| `src/backends/graphics/amigaaga/` | schermo AGA, dirty tiles con confronto del contenuto, overlay RGB332, cursore software, c2p in C e in asm 68020 |
| `src/backends/mixer/amigaaga/` | Paula via `audio.device` da un processo separato (priorità 5), doppio buffer in Chip RAM |
| `src/backends/events/amigaaga/` | tastiera (rawkey e keymap), mouse relativo, Ctrl-C |
| `src/backends/fs/amigaos3/` | filesystem AmigaOS 3: Lock/Examine/ExNext, elenco volumi senza deadlock |
| `src/engines/scumm/smush/` | `codec37m68k.S`: decoder dei filmati codec37 (modi 3 e 4) in assembly 68020 |
| `patches/` | patch al core di ScummVM: configure, guardie `__amigaos3__`, Paula alla frequenza di uscita, mono e senza filtri in virgola mobile, hash, splash, conversione audio mono, canali di debug; AGI PCjr a 11025 Hz, memoria VGA di Simon 2 ridotta; per v7: Rebel Assault escluso, cache risorse, buffer audio, iMuse a 11025 Hz, salto dei frame e copia dei frame SMUSH, codec37/codec47 |
| `installer/` | `installa.c`: installatore dei dischetti (archivio LHA diviso sui dischetti, decompressione lh5, requester ASL, `Assign ScummVM:` in `S:User-Startup`; i dischetti aggiuntivi vanno nel cassetto di `ScummVM:`) |
| `convertitore/` | Convertitore per Windows e Linux: prepara i giochi (ZIP → LHA e disco HDF) e crea i file di rilascio (`scummvm-aga-dist`: LHA con icone e dischetti ADF) |
| `tools/` | `hunk2raw.py` (hunk → immagine per REA), `opcheck.py` (verifica opcode 68020), `profile.py` (profiler, con nomi delle funzioni exec), `ogg2wav.sh` (tracce audio) |
| `test/` | test su host (c2p, IEEE single, `memcpy`/`memset`), test 68020 sotto vamos (c2p asm), test su Amiga (schermo AGA, float) |
| `docs/` | analisi REA del port AGA_030 di NovaCoder e verifica REA di questo port e della Kickstart |

## Build
```bash
./toolchain.sh work                     # estrae GCC 16 m68k-amigaos dall'immagine Docker (senza docker run)
./build.sh work                         # scarica ScummVM 2026.4.0, applica src/ + patch, compila gli eseguibili di varianti.txt e crea il pacchetto
```
Il risultato è in `work/dist/`:
- `ScummVM-AGA/`: il pacchetto, con i file dei motori in `data/` e i sorgenti in `Sorgenti/`;
- `ScummVM-AGA-2026.4.0.lha`: lo stesso con le icone del Workbench;
- `ScummVM-AGA-2026.4.0-ADF.zip`: 5 dischetti da 880 KB con l'installatore per il disco rigido;
- `ScummVM-AGA-2026.4.0-<gruppo>-ADF.zip`: i dischetti aggiuntivi di ogni altro eseguibile.

Con `JOBS=3` su 4 core i nove eseguibili richiedono circa 15 minuti.

 Con `TOOLCHAIN=/percorso/opt/m68k-amigaos` si usa una toolchain già estratta.

La build è ottimizzata per dimensione (`-Os`), con `-O2` solo sul codice eseguito per pixel, per campione o per frame (elenco in `src/backends/platform/amigaaga/amigaaga.mk`): l'eseguibile v7 passa così da 5,15 a 3,9 MB.

## Audio, sottotitoli e Workbench
- **Audio in un processo separato.** Prima Paula veniva rifornita solo quando il ciclo principale chiamava `update()`: nelle scene pesanti (fino a 470 ms senza chiamate) il doppio buffer si svuotava, con 69–75 scatti in 240 s di The Black Hole.
  - Ora un processo DOS a priorità 5 attende il segnale di `audio.device` e mixa il buffer successivo anche mentre il gioco disegna: 0 scatti in The Black Hole, Full Throttle e The Dig.
  - Buffer da 2048 campioni (186 ms invece di 371): la latenza dei suoni si dimezza. Configurabile con `audio_buffer_size`; `amiga_audio_task=false` torna al polling.
  - dlmalloc, buffer "lenti" e log sono protetti da `SignalSemaphore`; il processo si ferma con un comando confermato prima della chiusura del mixer.
  - Un'eccezione C++ non gestita (memoria esaurita) passa da `fatalError()`: audio fermato, schermo chiuso, messaggio, memoria restituita. Prima `abort()` lasciava il processo audio vivo nel codice scaricato.
- **Sottotitoli dei filmati differiti.** Il testo dei chunk `TRES` viene memorizzato e disegnato solo se il frame viene copiato (mostrato o ridisegnato): i frame saltati non costano né la copia da 64 KB né il disegno del testo.
- **Avvio da Workbench.** Un'icona progetto con ScummVM come strumento predefinito (o un cassetto passato con Shift + doppio clic) avvia il gioco del suo cassetto: `--path=<cassetto> --auto-detect`.
- **Percorsi lunghi.** Corretto un bug del filesystem: con percorsi oltre 23 caratteri `Lock()` riceveva una stringa già liberata (temporaneo distrutto prima della chiamata dentro le macro di `<proto/dos.h>`) e restituiva la directory corrente. Giochi in cassetti dal percorso lungo potevano non trovare `DATA/` o `VIDEO/`.

## Ottimizzazioni per gli A1200 con 8 MB (v7)
Misurate col profiler statistico sulle demo ufficiali di Full Throttle e The Dig:
- **Memoria:**
  - eseguibile `-Os`: −1,2 MB;
  - codice di Rebel Assault escluso: −0,38 MB;
  - cache risorse proporzionata alla memoria libera (`amiga_resource_cache`), invece di 6 MB;
  - buffer SMUSH SAUD allocati solo dove servono (Full Throttle e demo di The Dig);
  - buffer di crossfade di iMuse dimezzati;
  - buffer audio grandi in Chip RAM, così i codec video restano in Fast RAM.
- **Velocità:**
  - c2p solo per le tile realmente cambiate;
  - `memcpy`/`memset` per 68020: quelli di libnix chiamavano sempre `CopyMem` di exec, il 15% del tempo nei filmati;
  - il salto dei frame SMUSH:
    - corregge un bug dopo i seek di INSANE;
    - non forza la visualizzazione per i soli cambi di palette;
    - mostra almeno 1 frame su 5;
  - **iMuse Digital a 11025 Hz**, la frequenza a cui suona Paula, anche nel percorso usato da Full Throttle e dalla demo di The Dig:
    - i suoni a 22050 Hz vengono decimati 2:1 (media di due campioni, poi una sola lettura della tabella del volume);
    - il mixer di ScummVM non deve più ricampionare;
    - con `dimuse_sample_rate=22050` in `scummvm.ini` si torna alla frequenza originale;
  - **codec37 in assembly 68020** (`codec37m68k.S`, modi 3 e 4, con e senza FD/FE): è il codec dei filmati di Full Throttle e della demo di The Dig;
  - **nessuna copia del fotogramma** nei filmati: resta nel buffer del codec e viene copiato solo se qualcosa ci disegna sopra (sottotitoli, INSANE);
  - codec47 (filmati di The Dig completo): riempimenti a long invece che a byte e tabelle dei glifi in ordine nativo (big endian);
  - composizione del testo sulla grafica con la routine m68k di ScummVM scritta per il port Atari (quelle per i costumi non sono più veloci del C e restano spente);
  - mixer: una sola moltiplicazione per campione mono e buffer di Paula scritto a long;
  - controllo dei canali di debug senza ricerche in tabella quando nessun canale è attivo: SCUMM lo esegue a ogni lettura e scrittura di una variabile degli script (circa il 4% del tempo nei giochi v6).
- **Risultati** (68020 a 14 MHz, emulazione cycle-exact):
  - demo di Full Throttle (10 fps nominali): da circa 3,8 a 5,4 fotogrammi decodificati al secondo;
  - demo di The Dig (15 fps nominali): 5,4 fotogrammi al secondo con l'audio dei filmati; prima 4,6, ma i filmati erano muti per un bug;
  - The Black Hole (v6): conversione audio di ScummVM dal 6,5% al 3% del tempo e controllo dei canali di debug quasi gratuito (era circa il 4,6%).

## Test
- `test/run_c2p_test.sh`: c2p in C confrontato pixel per pixel con un riferimento (sull'host).
- `test/run_sfmath_test.sh`: moltiplicazione e divisione IEEE single in software, bit per bit contro la FPU dell'host (8 milioni di casi).
- `test/string_test.cpp`: `memcpy`/`memmove`/`memset` contro libc (200.000 casi casuali).
- `test/c2p_asm_test.cpp`: c2p asm 68020 contro c2p C, eseguito in emulazione 68020 con `vamos` (amitools).
- `test/codec37_asm_test.cpp`: codec37 asm contro il codice C (proc3 e proc4, con e senza FD/FE, flussi casuali con tutti i tipi di blocco), sotto `vamos`.
- `test/run_codec47_test.sh` (`codec47_test.cpp`): codec47 Amiga contro quello originale, compilati entrambi, su flussi sintetici e sui `.san` del Dig completo se disponibili, sotto `vamos`.
- Ogni test asm è stato controllato anche con mutazioni volute del codice, che il test deve rilevare.
- **Emulazione completa:** FS-UAE con A1200 (68020 a 14 MHz, AGA, 8 MB Fast), Kickstart 3.1 e Workbench 3.1 forniti dall'utente (non inclusi).
  - `ScummVM`: launcher, menu di gioco (Ctrl+F5), un gioco SCUMM v6 completo.
  - `ScummVM-v7`: demo ufficiali di Full Throttle e The Dig (filmati, sequenza in moto) e lo stesso gioco v6.
- `tools/opcheck.py`: nessuna istruzione FPU, MMU o 040/060 nel codice eseguibile.
- `test/make_tres_san.py` e `test/make_nut_font.py`: filmato con sottotitoli sintetici e font NUT di prova, per i sottotitoli differiti (demo di The Dig, che non ha font).
- Installatore: sotto `vamos` (decompressione bit per bit uguale a lhasa, CRC, archivio danneggiato rilevato, `S:User-Startup` aggiornato con copia di sicurezza) e in FS-UAE dal Workbench 3.1 con i 5 dischetti in DF1.
- Audio: A/B in parallelo sotto lo stesso carico, nuova versione contro la precedente: stessa velocità dei filmati, 0 underrun contro 10.

## Limiti noti
- Niente musica AdLib/MIDI emulata di default: troppo pesante su 68020. Restano voci, effetti, tracce WAV, la musica Paula delle versioni Amiga e iMuse Digital.
- Niente audio compresso (Vorbis, MP3, FLAC): le tracce vanno convertite con `tools/ogg2wav.sh`.
- Le scene che ridisegnano tutto lo schermo girano a 3-4 fps su un 68020 a 14 MHz.
- Filmati di Full Throttle e The Dig su 68020 a 14 MHz: circa 5 fotogrammi decodificati al secondo su 10-15 e circa 1 mostrato al secondo; l'audio occupa ancora circa un quarto della CPU.
- La prima apertura del menu di ScummVM richiede circa 25 secondi, per il parsing del tema della GUI.
- Demo di The Dig con 8 MB: si ferma per memoria insufficiente dopo il filmato iniziale, anche nella versione precedente. iMuse carica intera la musica della demo (una risorsa `SOUN` da 2,4 MB in `DIG.LA1`); il gioco completo usa i `.BUN` in streaming.
- Il test su hardware reale non è ancora stato fatto.

## Licenza
GNU General Public License versione 3 o successiva (testo in [`LICENSE`](LICENSE)), come ScummVM, da cui il port deriva. ScummVM è copyright dei suoi sviluppatori. Le modifiche e i file nuovi sono © 2026 Danny Ghost.

[`NOTICE.md`](NOTICE.md) elenca:
- le modifiche ai file di ScummVM 2026.4.0;
- i sorgenti ufficiali da usare, con il loro SHA-256;
- le licenze dei componenti di terze parti.

Port non ufficiale, non affiliato al team di ScummVM. Il pacchetto `.lha` e i dischetti includono i sorgenti corrispondenti (`Sorgenti/`).

Il diario di lavoro è in `STATO.md`, il piano in `PIANO.md`.
