# ScummVM-AGA Convertitore

Programma per Windows (e Linux, da riga di comando) che prepara i giochi di avventura per ScummVM-AGA sull'Amiga 1200: LucasArts (SCUMM), Sierra (AGI, SCI), Westwood, Adventure Soft, Revolution, Coktel, Delphine e gli altri motori di ScummVM-AGA.

Si trascina nella finestra lo **ZIP con il gioco** (file del gioco, audio e tutto il resto). Il programma restituisce:
- **`<gioco>.lha`**: il cassetto del gioco con un'icona **"Gioca"**, da scompattare sull'Amiga. L'icona avvia l'eseguibile adatto (`ScummVM:ScummVM`, `ScummVM:ScummVM-Sierra`, ...), quindi serve `Assign ScummVM: <cassetto di ScummVM-AGA>`, che l'installatore dei dischetti aggiunge da solo a `S:User-Startup`, e quell'eseguibile installato;
- **`<gioco>.hdf`**: un disco rigido virtuale per WinUAE o Amiga Forever con **l'eseguibile di ScummVM-AGA già dentro** (solo quello che serve al gioco, con i suoi file in `data/`) e il gioco pronto. Si monta come secondo disco, si apre il cassetto del gioco e si fa doppio clic su "Gioca".

## Cosa fa
- **Ingresso:** file ZIP (anche zip64 e oltre 4 GB) oppure una cartella. Il gioco viene cercato anche nelle sottocartelle.
- **Riconoscimento:**
  - giochi SCUMM dal file indice (`*.000`, `*.la0`, `*.sm0`, `00.lfl`, `000.lfl`, `disk01.lec`, `*.d64`): `ScummVM` (v0–v6) o `ScummVM-v7` (Full Throttle, The Dig);
  - gli altri motori con le tabelle di riconoscimento di ScummVM 2026.4.0 (`src/gamedb.inc`, creato da `tools/gen_gamedb.py`): circa 3300 versioni di 36 motori, con nomi e dimensioni dei file. Il programma sceglie l'eseguibile del gruppo del motore e mostra il titolo;
  - una versione non in elenco viene riconosciuta dai nomi di file tipici del motore, con un avviso;
  - segnala i giochi che non girano: The Curse of Monkey Island (v8), giochi Humongous, SCI32 (Phantasmagoria, Gabriel Knight 2, ...), giochi a 640x480 o a 16 bit, motori non inclusi, filmati SAN compressi, file BUN compressi.
- **Copia:** mantiene le sottocartelle (`DATA/`, `VIDEO/`, ...), salta installer, DOSBox e ScummVM delle edizioni digitali, accorcia i nomi a 30 caratteri e toglie quelli non validi per AmigaDOS. Gli eseguibili DOS/Windows restano solo per i motori che li leggono (TROLL.EXE, i file `.OVL` di Cruise for a Corpse, ...).
- **Tracce audio** `.ogg`, `.mp3`, `.flac`, `.wav` → WAV mono 8 bit a 11025 Hz, il formato che Paula suona senza decodifica (stb_vorbis, dr_mp3, dr_flac, ricampionamento con filtro).
- **Audio di ScummVM Tools** (`monster.so3`, `.sog`, `.sof`): ricostruisce il `MONSTER.SOU` originale non compresso, che un 68020 riesce a leggere.
- **Flight of the Amazon Queen in versione CD** (`queen.1c` compresso, come le versioni freeware inglese, francese, tedesca, italiana ed ebraica di scummvm.org): ricostruisce il file con il parlato non compresso, come sul CD (8 bit, 11840 Hz). Il resto del file resta identico. Per la versione italiana: 6745 voci, da 98 a 191 MB, in circa 15 secondi.
- Gli altri file audio compressi con ScummVM Tools (`.cmp`, `.vog`, `.so3`, `.mp3`/`.ogg`/`.fla` di Simon, Kyrandia, ITE, Tucker, Discworld, `resource.aud` SCI compresso, ...) non vengono copiati: il programma lo segnala e chiede i file originali.
- **Edizioni Remastered** (Day of the Tentacle, Monkey Island 1 e 2 Special Edition, Full Throttle Remastered): estrae i file del gioco classico dal contenitore (`tenta.cle`, `monkey1.pak`, `monkey2.pak`, `full.data`), anche dentro lo ZIP.
- **LHA:** compressione lh5 con intestazioni compatibili con LhA per Amiga.
- **HDF:** filesystem FFS (`DOS\1`) senza RDB, con la geometria che WinUAE usa per questi file (32 settori, 1 testina, 2 blocchi riservati), e il 10% di spazio libero (almeno 2 MB) per i salvataggi. Non è avviabile: Kickstart e Workbench non si possono distribuire.
- **Icone** `.info` del Workbench (cassetto, disco, strumento, progetto) scritte dal programma.

## Uso
**Windows:** `ScummVM-AGA-Convertitore.exe`, un solo file e niente da installare.
1. trascina lo ZIP nella finestra (o sull'icona del programma), oppure usa "Sfoglia...";
2. scegli la cartella di uscita e i formati;
3. premi "Converti".

Da riga di comando (Windows e Linux):
```
ScummVM-AGA-Convertitore.exe <gioco.zip|cartella> <cartella di uscita> [--name NOME] [--no-lha] [--no-hdf]
scummvm-aga-conv             <gioco.zip|cartella> <cartella di uscita> [--name NOME] [--no-lha] [--no-hdf]
scummvm-aga-conv             <gioco.zip|cartella> --detect
```
`--detect` dice solo quale gioco ha trovato, con motore, eseguibile e cartella.

## Compilazione
```bash
./build.sh <cartella ScummVM-AGA> [cartella di uscita]
```
- `<cartella ScummVM-AGA>` è il pacchetto creato da `../build.sh` (`work/dist/ScummVM-AGA`). Viene incluso nel programma e copiato nei dischi HDF.
- Servono g++, `x86_64-w64-mingw32-g++` e zlib per entrambi (`zlib1g-dev`, `libz-mingw-w64-dev`).
- Escono `ScummVM-AGA-Convertitore.exe` (Windows, statico) e `scummvm-aga-conv` (Linux).
- `scummvm-aga-dist` (`src/dist.cpp`) crea i file di rilascio di ScummVM-AGA: l'archivio LHA con le icone e i dischetti ADF di installazione. Lo usa `../build.sh`.

## Sorgenti
| File | Contenuto |
|---|---|
| `src/source.*` | lettura di ZIP (deflate con zlib, zip64, streaming) e cartelle |
| `src/convert.*` | riconoscimento del gioco e conversione completa |
| `src/games.*`, `src/gamedb.inc` | tabella dei giochi degli altri motori (da `tools/gen_gamedb.py`) |
| `src/audio.*` | decodifica ogg/mp3/flac/wav, ricampionamento, WAV 8 bit |
| `src/sou.*` | ricostruzione di `MONSTER.SOU` dai file di ScummVM Tools |
| `src/rebuild.*` | ricostruzione di `queen.1c` (Flight of the Amazon Queen CD) |
| `src/kapl.*` | contenitori delle edizioni Remastered |
| `src/lha.*` | archivi LHA (lh5) |
| `src/ffs.*` | immagini FFS: dischi HDF e dischetti ADF |
| `src/icon.*` | icone del Workbench |
| `src/dist.cpp` | file di rilascio di ScummVM-AGA (LHA con icone, dischetti) |
| `win32/` | finestra Windows, risorse, icona, manifest |
| `third_party/` | stb_vorbis, dr_mp3, dr_flac (pubblico dominio / MIT-0) |

## Prove
Fatte su Linux con la versione da riga di comando:
- LHA: estratti con `lha` e lhasa;
- HDF e ADF: controllati con `xdftool` (amitools), anche i blocchi di estensione della bitmap;
- tracce generate con ffmpeg, flac e lame;
- `MONSTER.SOU`: la demo di Full Throttle compressa con `scummvm-tools` e ricostruita. Offset e tag sono identici, l'audio molto simile (correlazione 0,978);
- contenitori Remastered: sintetici (`test/make_kapl.py`), nelle due varianti;
- FS-UAE con Workbench 3.1: disco HDF della demo di Full Throttle montato, doppio clic su "Gioca", il gioco parte;
- riconoscimento: 38 giochi freeware e demo di 30 motori. Per ognuno l'eseguibile scelto riconosce il gioco con `--detect` sotto vamos;
- rifiuti: cartelle sintetiche con i nomi e le dimensioni di Gabriel Knight (SCI32), The Feeble Files, Adibou 2 e Discworld 2;
- Flight of the Amazon Queen CD italiano (freeware): `queen.1c` ricostruito, riconosciuto da ScummVM come "CD/DOS/Italian", in FS-UAE parte con i sottotitoli in italiano;
- Drascula con `drascula-audio-2.0.zip` nella stessa cartella: tracce convertite in `audio/`, in FS-UAE la musica suona;
- dischi HDF di 40 giochi avviati in FS-UAE con "Gioca" equivalente (`--auto-detect`).

La finestra Windows è compilata ma non provata: Wine non funziona nell'ambiente di sviluppo. Il nucleo è lo stesso della versione Linux.

## Licenza
GNU GPL v3 o successiva, perché il programma include gli eseguibili di ScummVM-AGA. Le librerie in `third_party/` hanno le loro licenze (pubblico dominio / MIT-0), riportate nei file.
