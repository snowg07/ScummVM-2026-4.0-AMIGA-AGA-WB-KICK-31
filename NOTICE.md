# Notices: license, modifications and third-party components

## What it is
ScummVM-AGA is an **unofficial** port of ScummVM 2026.4.0 for Amigas with the AGA chipset and AmigaOS 3.x. It is not affiliated with the ScummVM team, nor endorsed or supported by it. "ScummVM" is the name of the ScummVM project and is used here only to indicate which program the port is derived from.

## License
ScummVM is copyright of its developers: see the `COPYRIGHT` and `AUTHORS` files in the ScummVM sources, which are also included in the ScummVM-AGA package.

The modifications and new files of this port are Copyright © 2026 Danny Ghost.

Everything is distributed under the **GNU General Public License, version 3 or (at your option) any later version**. The full text is in the [`LICENSE`](LICENSE) file.

The same terms apply to:
- the Amiga executables;
- the LHA package;
- the ADF floppy disks;
- the Install-ScummVM program;
- the Converter for Windows and Linux. The Converter includes the ScummVM-AGA executables and copies them onto the HDF disks it creates.

## Modifications to ScummVM 2026.4.0 (November and December 2026)
The modifications to the original ScummVM files are in `patches/scummvm-2026.4.0-amigaaga.patch`. They concern:
- configuration and build:
  - `configure`
  - `Makefile.common`
  - `backends/module.mk`
  - `base/version.cpp`
- core:
  - `backends/events/default/default-events.cpp`
  - `base/main.cpp`
  - `base/plugins.cpp`
  - `common/compression/unarj.cpp`
  - `common/debug.cpp`
  - `common/endian.h`
  - `common/formats/xmlparser.cpp`
  - `common/hashmap.cpp`
  - `common/keyboard.h`
  - `common/path.cpp`
  - `engines/dialogs.cpp`
  - `engines/engine.cpp`
- audio:
  - `audio/mods/paula.cpp`
  - `audio/mods/paula.h`
  - `audio/rate.cpp`
  - `audio/softsynth/emumidi.h`
  - `backends/midi/camd.cpp`
- engines:
  - `engines/access/access.cpp`
  - `engines/agi/sound_pcjr.h`
  - `engines/agos/agos.cpp`
  - `engines/dgds/decompress.cpp`
  - `engines/dgds/decompress.h`
  - `engines/lure/sound.cpp`
- SCUMM engine:
  - `engines/scumm/actor.cpp`
  - `engines/scumm/actor.h`
  - `engines/scumm/base-costume-optimised.cpp`
  - `engines/scumm/base-costume.h`
  - `engines/scumm/costume.cpp`
  - `engines/scumm/detection.cpp`
  - `engines/scumm/dialogs.cpp`
  - `engines/scumm/dialogs.h`
  - `engines/scumm/gfx.cpp`
  - `engines/scumm/gfx_gui.cpp`
  - `engines/scumm/module.mk`
  - `engines/scumm/resource.cpp`
  - `engines/scumm/saveload.cpp`
  - `engines/scumm/script.cpp`
  - `engines/scumm/script_v6.cpp`
  - `engines/scumm/scumm.cpp`
  - `engines/scumm/scumm.h`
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
- graphics:
  - `graphics/scaler/thumbnail_intern.cpp`
  - `graphics/surface.cpp`
- GUI:
  - `gui/ThemeEngine.cpp`
  - `gui/ThemeEngine.h`
  - `gui/ThemeEval.cpp`
  - `gui/ThemeEval.h`
  - `gui/ThemeParser.h`
  - `gui/about.cpp`
  - `gui/about.h`

Most modifications are enclosed in `#ifdef AMIGAAGA` or carry an "AmigaOS 3 AGA port" comment; the others are small unconditional changes. The patch file shows every changed line.

New files, added to the ScummVM tree (in `src/`):
- the AmigaOS 3 AGA backend, in the folders:
  - `backends/platform/amigaaga/`
  - `backends/graphics/amigaaga/`
  - `backends/mixer/amigaaga/`
  - `backends/events/amigaaga/`
  - `backends/fs/amigaos3/`
- `engines/scumm/smush/codec37m68k.S`, `engines/scumm/amigaaga-costume.S`,
  `engines/scumm/amigaaga-costume-scaled.h`, `engines/scumm/amigaaga-actor-redraw.cpp`.

Programs written for this project:
- the installer `installer/install.c`;
- the Converter (`converter/`);
- the scripts in `tools/`;
- the tests in `test/`.

## Corresponding source
To rebuild the executables exactly, you need:
1. this repository: patches, new files, build scripts;
2. the official ScummVM 2026.4.0 sources:
   - <https://downloads.scummvm.org/frs/scummvm/2026.4.0/scummvm-2026.4.0.zip>
   - SHA-256: `575fef37a3358c09c7a54d6a585de51bc306ede7232bdf7139911f1a2a7c99ad`
   - the same sources are in the `v2026.4.0` tag of <https://github.com/scummvm/scummvm>
   - `build.sh` downloads them and verifies the checksum before using them.

The compiler is GCC for m68k-amigaos, which `toolchain.sh` extracts from the specified image. It is not part of the distributed program.

## Third-party components
- **In the Converter:**
  - stb_vorbis (Sean Barrett): public domain, or MIT license;
  - dr_mp3 and dr_flac (David Reid): public domain, or MIT-0.
  - They are in `converter/third_party/`, with their licenses at the end of each file.
- **zlib 1.3.1** (Jean-loup Gailly and Mark Adler), linked into the Converter for Windows, under this license:

  > This software is provided 'as-is', without any express or implied warranty. In no event will the authors be held liable for any damages arising from the use of this software.
  >
  > Permission is granted to anyone to use this software for any purpose, including commercial applications, and to alter it and redistribute it freely, subject to the following restrictions:
  >
  > 1. The origin of this software must not be misrepresented; you must not claim that you wrote the original software. If you use this software in a product, an acknowledgment in the product documentation would be appreciated but is not required.
  > 2. Altered source versions must be plainly marked as such, and must not be misrepresented as being the original software.
  > 3. This notice may not be removed or altered from any source distribution.
- **dlmalloc 2.8.6** (Doug Lea), in `amigaaga-dlmalloc.cpp`: public domain (CC0).
- **lh5 format:** the Converter's compressor and Install-ScummVM's decompressor follow ar002 by Haruhiko Okumura, which is in the public domain.
- **In the Amiga executables:**
  - the GCC runtime libraries (libgcc, libstdc++), licensed under GPLv3 and the GCC Runtime Library Exception;
  - the libnix C library of the amiga-gcc toolchain: <https://github.com/bebbo/libnix>.
- **ScummVM components** with different licenses: their texts are in the `COPYING.*` files of the package (LGPL, BSD, MIT, Apache, ISC, MPL, OFL and others).

## What is not included
The following are not included and must not be distributed with this project: games, Kickstart, Workbench, the AmigaOS development kit (NDK). They are protected by copyright, and the original copies are required.

`docs/verification.md` documents a defect in the `mathieeesingbas.library` of Kickstart 3.1. It contains only addresses and an 18-byte table, not the ROM code.
