# Avvisi: licenza, modifiche e componenti di terze parti

## Che cos'è
ScummVM-AGA è un port **non ufficiale** di ScummVM 2026.4.0 per Amiga con chipset AGA e AmigaOS 3.x. Non è affiliato al team di ScummVM, né approvato o supportato da esso. "ScummVM" è il nome del progetto ScummVM e qui serve solo a indicare da quale programma deriva il port.

## Licenza
ScummVM è copyright dei suoi sviluppatori: vedi i file `COPYRIGHT` e `AUTHORS` dei sorgenti di ScummVM, inclusi anche nel pacchetto ScummVM-AGA.

Le modifiche e i file nuovi di questo port sono Copyright © 2026 Danny Ghost.

Tutto è distribuito con la **GNU General Public License, versione 3 o (a tua scelta) qualsiasi versione successiva**. Il testo completo è nel file [`LICENSE`](LICENSE).

Valgono le stesse condizioni per:
- gli eseguibili per Amiga;
- il pacchetto LHA;
- i dischetti ADF;
- il programma Installa;
- il Convertitore per Windows e Linux. Il Convertitore include gli eseguibili di ScummVM-AGA e li copia nei dischi HDF che crea.

## Modifiche a ScummVM 2026.4.0 (novembre 2026)
Le modifiche ai file originali di ScummVM stanno in `patches/scummvm-2026.4.0-amigaaga.patch`. Riguardano:
- configurazione e build:
  - `configure`
  - `Makefile.common`
  - `backends/module.mk`
  - `base/version.cpp`
- core:
  - `common/compression/unarj.cpp`
  - `common/debug.cpp`
  - `common/hashmap.cpp`
  - `common/keyboard.h`
  - `common/path.cpp`
  - `engines/engine.cpp`
- audio:
  - `audio/mods/paula.cpp`
  - `audio/mods/paula.h`
  - `audio/rate.cpp`
- motori:
  - `engines/access/access.cpp`
  - `engines/agi/sound_pcjr.h`
  - `engines/agos/agos.cpp`
  - `engines/dgds/decompress.cpp`
  - `engines/dgds/decompress.h`
  - `engines/lure/sound.cpp`
- motore SCUMM:
  - `engines/scumm/module.mk`
  - `engines/scumm/saveload.cpp`
  - `engines/scumm/scumm.cpp`
  - `engines/scumm/imuse_digi/dimuse_defs.h`
  - `engines/scumm/imuse_digi/dimuse_dispatch.cpp`
  - `engines/scumm/imuse_digi/dimuse_engine.cpp`
  - `engines/scumm/imuse_digi/dimuse_engine.h`
  - `engines/scumm/imuse_digi/dimuse_files.cpp`
  - `engines/scumm/imuse_digi/dimuse_internalmixer.cpp`
  - `engines/scumm/smush/codec37.cpp`
  - `engines/scumm/smush/codec37.h`
  - `engines/scumm/smush/codec47.cpp`
  - `engines/scumm/smush/codec47.h`
  - `engines/scumm/smush/smush_player.cpp`
  - `engines/scumm/smush/smush_player.h`

Le modifiche nel codice sono segnate da commenti "AmigaOS 3 AGA port" e, nella maggior parte dei casi, racchiuse in `#ifdef AMIGAAGA`.

File nuovi, aggiunti all'albero di ScummVM (in `src/`):
- il backend per AmigaOS 3 AGA, nelle cartelle:
  - `backends/platform/amigaaga/`
  - `backends/graphics/amigaaga/`
  - `backends/mixer/amigaaga/`
  - `backends/events/amigaaga/`
  - `backends/fs/amigaos3/`
- `engines/scumm/smush/codec37m68k.S`.

Programmi scritti per questo progetto:
- l'installatore `installer/installa.c`;
- il Convertitore (`convertitore/`);
- gli script in `tools/`;
- i test in `test/`.

## Sorgenti corrispondenti
Per ricostruire esattamente gli eseguibili servono:
1. questo repository: patch, file nuovi, script di build;
2. i sorgenti ufficiali di ScummVM 2026.4.0:
   - <https://downloads.scummvm.org/frs/scummvm/2026.4.0/scummvm-2026.4.0.zip>
   - SHA-256: `575fef37a3358c09c7a54d6a585de51bc306ede7232bdf7139911f1a2a7c99ad`
   - gli stessi sorgenti sono nel tag `v2026.4.0` di <https://github.com/scummvm/scummvm>
   - `build.sh` li scarica e controlla il checksum prima di usarli.

Il compilatore è GCC per m68k-amigaos, che `toolchain.sh` estrae dall'immagine indicata. Non fa parte del programma distribuito.

## Componenti di terze parti
- **Nel Convertitore:**
  - stb_vorbis (Sean Barrett): pubblico dominio, oppure licenza MIT;
  - dr_mp3 e dr_flac (David Reid): pubblico dominio, oppure MIT-0.
  - Si trovano in `convertitore/third_party/`, con le loro licenze in fondo a ogni file.
- **zlib 1.3.1** (Jean-loup Gailly e Mark Adler), collegata nel Convertitore per Windows, con questa licenza:

  > This software is provided 'as-is', without any express or implied warranty. In no event will the authors be held liable for any damages arising from the use of this software.
  >
  > Permission is granted to anyone to use this software for any purpose, including commercial applications, and to alter it and redistribute it freely, subject to the following restrictions:
  >
  > 1. The origin of this software must not be misrepresented; you must not claim that you wrote the original software. If you use this software in a product, an acknowledgment in the product documentation would be appreciated but is not required.
  > 2. Altered source versions must be plainly marked as such, and must not be misrepresented as being the original software.
  > 3. This notice may not be removed or altered from any source distribution.
- **dlmalloc 2.8.6** (Doug Lea), dentro `amigaaga-dlmalloc.cpp`: pubblico dominio (CC0).
- **Formato lh5:** il compressore del Convertitore e il decompressore di Installa seguono ar002 di Haruhiko Okumura, di pubblico dominio.
- **Negli eseguibili per Amiga:**
  - le librerie di runtime di GCC (libgcc, libstdc++), con licenza GPLv3 e GCC Runtime Library Exception;
  - la libreria C libnix della toolchain amiga-gcc: <https://github.com/bebbo/libnix>.
- **Componenti di ScummVM** con licenze diverse: i loro testi sono nei file `COPYING.*` del pacchetto (LGPL, BSD, MIT, Apache, ISC, MPL, OFL e altri).

## Cosa non è incluso
Non sono inclusi e non vanno distribuiti con questo progetto: giochi, Kickstart, Workbench, il kit di sviluppo AmigaOS (NDK). Sono protetti da copyright e servono le copie originali.

`docs/VERIFICA-REA.md` documenta un difetto della `mathieeesingbas.library` della Kickstart 3.1. Riporta solo indirizzi e una tabella di 18 byte, non il codice della ROM.
