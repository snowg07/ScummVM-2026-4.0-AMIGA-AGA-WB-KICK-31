ScummVM 2026.4.0 for AGA Amigas (AmigaOS 3.x, 68020) - native port
==================================================================

An UNOFFICIAL port of ScummVM 2026.4.0 to the Amiga 1200 (and A4000/CD32)
with the AGA chipset, with no graphics card (RTG), no SDL and no AHI: a
256-color AGA screen, audio sent straight to the Paula chip, input from
Intuition. It is neither distributed nor supported by the ScummVM team.

Nine executables, each with a group of ScummVM engines (all of them
together would not fit in 8 MB of Fast RAM):

  ScummVM           LucasArts, SCUMM engine v0-v6, the lightest one.
                    Maniac Mansion, Zak McKracken, Indiana Jones 3 and 4,
                    Loom, Monkey Island 1 and 2, Day of the Tentacle,
                    Sam & Max and fan-made games on the same engines.
  ScummVM-v7        SCUMM v0-v7: all of the above plus FULL THROTTLE and
                    THE DIG (SMUSH videos and iMuse digital audio).
  ScummVM-Sierra    King's Quest 1-6, Space Quest 0-5, Leisure Suit Larry
                    1-6, Police Quest 1-3, Quest for Glory 1-3, Laura Bow
                    1-2, EcoQuest 1-2, Conquests of Camelot and Longbow,
                    Codename: Iceman, Mixed-Up Mother Goose... (AGI and
                    SCI games up to SCI1.1); Rise of the Dragon, Heart of
                    China, The Adventures of Willy Beamish (Dynamix).
  ScummVM-Fantasy   The Legend of Kyrandia 1-3, Simon the Sorcerer 1-2,
                    Elvira 1-2, Waxworks, Personal Nightmare, Inherit the
                    Earth, Flight of the Amazon Queen.
  ScummVM-Europe    Gobliiins, Gobliins 2, Goblins 3, Ween, Bargon Attack,
                    Fascination, Lost in Time, Inca 2, Geisha (Coktel);
                    Future Wars, Operation Stealth, Cruise for a Corpse
                    (Delphine); Nippon Safes; Teen Agent; Drascula.
  ScummVM-Misc      Beneath a Steel Sky, Lure of the Temptress, DreamWeb,
                    Chewy, Hugo 1-3, Bud Tucker in Double Trouble, Voyeur,
                    The Labyrinth of Time (DOS), Return to Zork, The
                    Manhole, Leather Goddesses of Phobos 2, Draci
                    Historie, Soltys, Sfinx.
  ScummVM-90s       The Lost Files of Sherlock Holmes: The Case of the
                    Serrated Scalpel; Amazon: Guardians of Eden, Martian
                    Memorandum, Noctropolis; Discworld; Duckman.
  ScummVM-Ringworld Ringworld, Return to Ringworld, Blue Force.
  ScummVM-MADS      Rex Nebular, Dragonsphere, Return of the Phantom.

The AGA screen used here is 320 pixels wide with 256 colors: games at
640x480 or in 16-bit color do not run (SCI32 games such as Gabriel Knight
and Phantasmagoria, The Feeble Files, I Have No Mouth, Discworld 2, Broken
Sword, The Curse of Monkey Island...). Rebel Assault, the Humongous games,
Lands of Lore and Eye of the Beholder are not included. The Converter
recognizes these games and tells you why they cannot run.

You do not need to know which executable to use: the Converter picks it
by itself and links it to the game's "Play" icon.


REQUIREMENTS
------------
- An Amiga with the AGA chipset: A1200, A4000 or CD32 with an expansion.
- 68020 CPU or better (the 68EC020 of a stock A1200 is fine).
  No FPU is needed.
  A 68030 or better is recommended. On a 68020 at 14 MHz the games
  work, but the heavier ones (Day of the Tentacle, Sam & Max, The Black
  Hole) play slower than intended, and a new room coming up or a
  scrolling screen is jerky (see PERFORMANCE).
- 8 MB of Fast RAM. The executables take 3.7 to 4.4 MB; with only the
  2 MB of Chip RAM of a stock A1200 there is not enough room.
- Kickstart 3.1 or later and Workbench 3.x installed.
  LIBS: must contain the standard Workbench libraries:
    mathieeedoubbas.library, mathieeedoubtrans.library,
    mathieeesingtrans.library

For Full Throttle and The Dig, 8 MB of Fast RAM is not enough:
- Full Throttle: the demo runs with 8 MB, the full game needs more memory.
  On a 68020 at 14 MHz the videos are also very slow (see PERFORMANCE);
- The Dig: with 8 MB of Fast RAM the demo stops for lack of memory after
  the opening video: its music is a single 2.4 MB resource, loaded into
  memory all at once;
- recommended for both: a 68030 (or better) with at least 16 MB of Fast
  RAM. Zorro III RAM (A4000, or an A1200 with a Zorro III busboard) works
  too.


INSTALLATION
------------
From floppies (ScummVM-AGA-2026.4.0-ADF.zip, 5 floppies of 880 KB): boot
Workbench from the hard disk, insert floppy 1 and open the
"Install-ScummVM" icon. Choose the drawer in which to create ScummVM-AGA
and insert the other floppies when AmigaDOS asks for them. At the end the
installer can add "Assign ScummVM: <drawer>" to S:User-Startup; this is
needed by the "Play" icons of the games prepared with the Converter (see
below). These floppies contain ScummVM and ScummVM-v7.

The other executables have their own add-on floppies, to be installed
after the base ones, and only if you need them:
  ScummVM-AGA-2026.4.0-Sierra-ADF.zip      ScummVM-Sierra     (3 floppies)
  ScummVM-AGA-2026.4.0-Fantasy-ADF.zip     ScummVM-Fantasy    (5 floppies)
  ScummVM-AGA-2026.4.0-Europe-ADF.zip      ScummVM-Europe     (3 floppies)
  ScummVM-AGA-2026.4.0-Misc-ADF.zip        ScummVM-Misc       (3 floppies)
  ScummVM-AGA-2026.4.0-90s-ADF.zip         ScummVM-90s        (3 floppies)
  ScummVM-AGA-2026.4.0-Ringworld-ADF.zip   ScummVM-Ringworld  (3 floppies)
  ScummVM-AGA-2026.4.0-MADS-ADF.zip        ScummVM-MADS       (3 floppies)
Same procedure: floppy 1, "Install-ScummVM" icon. The installer finds the
ScummVM-AGA drawer through the ScummVM: assign (or asks you for it) and
adds the executable there, with its files in the data/ drawer.

From the LHA archive: extract ScummVM-AGA-2026.4.0.lha wherever you
like, for example to Work: (lha x ScummVM-AGA-2026.4.0.lha Work:). The
archive contains all the executables.

ScummVM needs nothing else: it runs from the drawer it is in, even from
CompactFlash, from another disk or (under emulation) from an HDF file.

STARTING
--------
The easiest way is the Converter (see below). By hand: copy the files of
each game into a drawer of its own, for example Work:Games/DOTT/
(TENTACLE.000, TENTACLE.001, MONSTER.SOU, ...) and use the executable of
its group (see the table at the beginning). For Full Throttle and The Dig
use ScummVM-v7.
Some engines read a file from the data/ drawer of ScummVM-AGA (sky.cpt,
queen.tbl, kyra.dat, lure.dat, drascula.dat, teenagent.dat, hugo.dat,
access.dat): the installer of the add-on floppies puts them there.

From Workbench:
- double-click ScummVM: it opens the launcher;
- to start a game straight away: select the game's drawer, hold down
  Shift and double-click the ScummVM icon; or create a project icon in
  the game's drawer with ScummVM as its default tool (this is the "Play"
  icon that the Converter creates).

From the Shell:
     cd Work:ScummVM-AGA
     ScummVM                                  (opens the launcher)
     ScummVM --path=Work:Games/DOTT --auto-detect    (starts the game now)
The program manages its stack by itself: the Stack command is not needed.
From the Shell you can also quit by pressing Ctrl-C.

Configuration and saved games are kept in the program's drawer:
  PROGDIR:scummvm.ini and PROGDIR:saves/
All the executables share the same configuration and saved games: the
launcher of each one also shows the games of the others, which, however,
only start with their own executable.
Saved games have no thumbnail picture: making one took tens of seconds
on a 68020.


CONVERTER (WINDOWS)
-------------------
ScummVM-AGA-Converter.exe (the Converter) prepares games on a Windows PC:
drag into its window the ZIP (or the folder) with the game's files, just
as you bought or downloaded it. The program:
- recognizes the game (about 3300 versions, from the ScummVM tables) and
  picks the right executable;
- creates <game>.lha, the game's drawer with the "Play" icon, to be
  extracted on the Amiga (it needs ScummVM-AGA installed with that
  executable, and the ScummVM: assign), and/or <game>.hdf, a hard disk
  for WinUAE or Amiga Forever with the executable already inside;
- on request creates <game>-standalone.lha, for a real Amiga without
  ScummVM-AGA: unpacked anywhere, it is the game's drawer with the
  "Play" icon and a ScummVM drawer inside with the executable it needs.
  Nothing to install; saved games stay in that drawer;
- converts .ogg/.mp3/.flac tracks to WAV for Paula, rebuilds the audio
  of SCUMM games and of Flight of the Amazon Queen CD (including the free
  Italian version) that was compressed with ScummVM Tools, and extracts
  the classic games from the Remastered editions;
- "Audio 22050 Hz" (off by default): music and speech at 22050 Hz
  instead of 11025, clearer but heavier, for a 68030 or better. Leave
  it off for a 68020. The game's "Play" icon gets the tool type
  OUTPUT_RATE=22050 and ScummVM uses that rate for that game only;
- "MIDI device through CAMD" (off by default): the game's music goes
  to a MIDI device, see MUSIC below. The "Play" icon gets the tool types
  MUSIC_DRIVER=camd and NATIVE_MT32=false, or NATIVE_MT32=true if you
  tick the MT-32 box;
- refuses the games that cannot run, and says why.
For Drascula with music: put the game's files and the audio/ folder from
drascula-audio-2.0.zip in the same folder.


FULL THROTTLE AND THE DIG: REQUIRED FILES
-----------------------------------------
Copy the game's folder from the CD as it is, with its subfolders:
- Full Throttle: FT.LA0, FT.LA1, MONSTER.SOU, DATA/, VIDEO/
- The Dig:       DIG.LA0, DIG.LA1, DIGMUSIC.BUN, DIGVOICE.BUN, VIDEO/
Do not use audio files compressed with the ScummVM tools (.SOG, .SO3,
.SOF, compressed BUN): the 68020 cannot decode them.
The .BUN files are large and are read continuously: keep them on a fast
disk (preferably with PFS3).

Memory: the SCUMM games keep the rooms, costumes, scripts and sounds they
have loaded in a resource cache. Its size is a quarter of the memory free
at startup, from 600 KB to 6 MB (the games up to Sam & Max never get less
than their usual 550 KB). You can change it in scummvm.ini, section
[scummvm]:
  amiga_resource_cache=1024      (value in KB)
A larger cache avoids reloading from disk; a smaller one leaves more
memory for everything else.

Audio: Paula is fed by a separate process ("ScummVM audio", priority 5),
which runs even while the game is busy drawing: no more stuttering in
heavy scenes. The buffer is 512 samples (about 46 ms): a sound comes 46
to 93 ms after the game asks for it. In scummvm.ini, section [scummvm]:
  audio_buffer_size=1024       (longer buffer, more latency; or 2048)
  amiga_audio_task=false       (old method, without the separate process)

The digital audio of Full Throttle and The Dig is mixed at 11025 Hz, the
rate at which Paula plays in this version (the original files are at
22050 Hz). On a 68030 or better you can go back to the original rate in
scummvm.ini, section [scummvm]:
  dimuse_sample_rate=22050

Paula plays at 11025 Hz. For all games on a 68030 or better, in
scummvm.ini, section [scummvm]:
  output_rate=22050
For one game only, add the tool type OUTPUT_RATE=22050 to its "Play"
icon (Information... in the Workbench Icons menu); the Converter does
it with "Audio 22050 Hz". Raising the rate gives clearer sound only if
the game's audio files are at 22050 Hz too.


AUDIO TRACKS .ogg/.mp3/.flac
----------------------------
Some games, especially fan-made ones, have their music in compressed
files (track01.ogg, ...). A 68020 without an FPU cannot decode them in
real time, so this version only reads uncompressed WAV files.

Convert them once and for all on a PC with the included ogg2wav.sh script
(requires ffmpeg):
    ./ogg2wav.sh game_folder
The script creates track01.wav, track02.wav, ... in 8-bit mono at
11025 Hz, the lightest format for Paula. Copy the .wav files into the
game's drawer on the Amiga; the .ogg files are no longer needed.


MUSIC
-----
Emulating the AdLib FM chip is too heavy for a 68020 at 14 MHz: the
AdLib/MIDI music of PC games is off by default. Instead, each engine
uses the lightest device that can still play the game's music:
- Amiga versions (Simon, Elvira, Future Wars, Operation Stealth, Nippon
  Safes, Flight of the Amazon Queen, Gobliiins, ITE, the Sierra SCI and
  LucasArts games for Amiga, ...): their original Paula music. Two
  exceptions: Monkey Island 2 and Indiana Jones and the Fate of Atlantis
  for Amiga stay without music unless you add the tool type
  MUSIC_DRIVER=amiga to their "Play" icon (not tried: there was no such
  game to test);
- Sierra AGI games for PC, Amiga, Atari ST and Mac, and SCI games for
  PC: the PCjr/Tandy music and sound effects (3 square-wave voices), as
  on those machines;
- Kyrandia 1 and 2 and the MADS games for PC: the PC speaker;
- all games: digital voices and effects, WAV tracks, and the digital
  (iMuse) music of Full Throttle and The Dig.
PC games with AdLib or MIDI music only (Beneath a Steel Sky, Lure, Flight
of the Amazon Queen for PC, Sherlock Holmes, Ringworld, ...) are left
without music, but keep their voices and effects, unless you have a MIDI
device (see "Real MIDI" below).

This choice applies only if you have not set a music device in the
game's options or in the global options. To turn it off, in scummvm.ini,
section [scummvm]:
  amiga_music_defaults=false
The PC speaker music of Kyrandia takes about a fifth of the speed on a
68020 at 14 MHz. To turn off the music that comes from this choice (PC
speaker, PCjr, the Sierra and Gobliiins music for Amiga), add this tool
type to the game's "Play" icon (Information... in the Workbench Icons
menu):
  MUSIC_DRIVER=null
It does nothing to the Paula music of the other Amiga versions (apart
from the two LucasArts games above), to digital music or to WAV tracks.
With a 68030/040/060 you can try setting "adlib" as the music device in
the options.

Real MIDI (CAMD): with a MIDI interface and a Roland MT-32, an mt32-pi, a
Sound Canvas or another General MIDI module, ScummVM can send the music
of the PC games to it through CAMD. It costs almost no CPU time. You need
camd.library in LIBS: and the CAMD driver of your MIDI interface in
DEVS:Midi/ (neither is part of this package). ScummVM uses the first CAMD
output port whose name contains "out" (for example "out.0"); to choose
another one:
  SetEnv DefMidiOut <port name>      (copy ENV:DefMidiOut to ENVARC: to
                                      keep it)
It is the same ScummVM, there is no separate CAMD version: you turn it
on where it suits you.
- For one game: add these tool types to its "Play" icon (Information...
  in the Workbench Icons menu); the Converter writes them with "MIDI
  device through CAMD":
    MUSIC_DRIVER=camd
    NATIVE_MT32=true    for a real MT-32 or an mt32-pi in MT-32 mode
    NATIVE_MT32=false   for General MIDI (mt32-pi in GM mode, SC-55, ...)
  Without NATIVE_MT32 the game follows native_mt32 in scummvm.ini.
- For all games: in scummvm.ini, section [scummvm] (or in the Options:
  Audio tab, preferred device "CAMD"; MT-32 tab, "True Roland MT-32"):
    music_driver=camd
    native_mt32=true    as above, false for General MIDI
Games with MT-32 music (Sierra SCI, Monkey Island 2, Indiana Jones 4,
Kyrandia, ...) sound best with native_mt32=true and an MT-32 or mt32-pi.
The Amiga versions keep their Paula music, and games with digital music
only (Full Throttle, The Dig) are not affected. Old PC games that only
have PC speaker or PCjr music (Maniac Mansion, Zak McKracken, ...) play
that. If camd.library is missing, ScummVM stops with "Could not open
'camd.library'". If the name in MUSIC_DRIVER is not a device ScummVM
knows, the tool type is ignored.
The MIDI output was not tried under emulation (the test setup had no
camd.library and no MIDI device): see STATUS.


KEYS
----
  Ctrl+F5   ScummVM menu (load, save, options, quit). Opening it for the
            first time takes about 7 seconds on a 68020 at 14 MHz.
  F5        the game's own menu, for games that have one.
  Esc       skips scenes and videos.
  Ctrl-C    (from the Shell) closes ScummVM.


PERFORMANCE
-----------
Measured under cycle-exact emulation (FS-UAE) on an A1200 68020 at 14 MHz
with 8 MB of Fast RAM, Kickstart 3.1 and Workbench 3.1:
- Normal scenes: about 15-20 updates per second.
- Scenes that redraw the whole screen on every frame: 3-4 frames per
  second (the chunky-to-planar conversion of 320x200 pixels takes about
  100 ms on a 68020 at 14 MHz). This is why a new room coming up and a
  room that scrolls are jerky on a 68020; a 68030 or better is
  recommended for smooth play.
- Day of the Tentacle, Sam & Max and the fan games made with the same
  engine (The Black Hole): when several characters stand close together
  only the columns of the screen where something changed are drawn
  again, not every character in full. The picture is the same. If you
  ever see a difference, in scummvm.ini, section [scummvm]:
    amiga_actor_redraw=0         (the original way, slower)
- Day of the Tentacle, Sam & Max and fan games on that engine: when the
  machine cannot keep the pace of the game, some frames are not drawn
  (the game goes on, the picture is updated at the next one). The game
  runs closer to its real speed, with fewer pictures per second. In
  scummvm.ini, section [scummvm]:
    amiga_frame_skip=0           (every frame is drawn, slower game)
    amiga_frame_skip=2           (up to two frames in a row not drawn)
- Screen shake (SCUMM games): the screen is scrolled by the hardware
  instead of being drawn again at every step. If the picture looks wrong
  while it shakes, in scummvm.ini, section [scummvm]:
    amiga_hw_shake=0             (the shake is drawn, slower)
- Full Throttle bike fights: the game asks for 12 frames per second; a
  68020 at 14 MHz runs the first fight of the demo at about 4, with about
  1.3 pictures per second (some frames are run but not drawn). In
  scummvm.ini, section [scummvm]:
    amiga_fight_skip=4           (faster fight, fewer pictures)
    amiga_fight_skip=0           (every frame is drawn, slower fight)
    amiga_fight_hold=3           (the road is updated every 3 pictures,
                                  a few more pictures per second)
- Starting a game: about 8 seconds.
- Full Throttle and The Dig videos (official demos): the 68020 at 14 MHz
  decodes about 5 frames per second out of the 10-15 intended and shows
  about one per second. So the videos play slowed down and jerky (the
  audio, however, does not break up). Press Esc to skip them.
  Subtitles are drawn only on the frames that are shown.
  The video decoder (codec37) is written in 68020 assembly and the
  digital audio is mixed at 11025 Hz: compared with the previous version
  the videos are about 30% faster.
- Faster processors, measured under emulation with the A1200's 68020
  clocked at 25 and 50 MHz as a stand-in for a 68030 (the emulator's own
  68030 timing could not be used). At 50 MHz the Full Throttle videos
  play at full speed with every frame shown, and the first bike fight
  of the demo runs at full speed (12 frames per second) with about 7
  pictures per second. At 25 MHz that fight runs at about 8 frames per
  second with about 2.7 pictures per second. A real 68030 has a small
  data cache, and real Fast RAM is slower than the emulated one: take
  these figures as estimates.
- A fast filesystem (PFS3) shortens loading times.


TECHNICAL NOTES
---------------
- Kickstart 3.1 has a bug in the mathieeesingbas.library in ROM: on
  Amigas without an FPU, single-precision multiplication and division
  crash the system (guru 8000000B). ScummVM AGA fixes this by itself at
  startup and restores everything on exit.
- If the system was booted without SetPatch, ScummVM enables AGA mode
  anyway (SetChipRev).
- The large audio buffers are kept in Chip RAM, to leave the Fast RAM
  for graphics and videos.
- If memory runs out, ScummVM stops with a message, stops the audio,
  closes the screen and gives all the memory back to the system.
  With 8 MB of Fast RAM the demo of The Dig stops this way after the
  opening video (2.4 MB of music in a single resource).
- Diagnostics:
    ScummVM --debuglevel=1 ...   writes the log to PROGDIR:scummvm.log
    ScummVM --debuglevel=4 ...   adds the profiler (PROGDIR:profile.bin)


STATUS
------
Tested under emulation (FS-UAE, A1200 68020 at 14 MHz, AGA, 8 MB Fast,
Kickstart 3.1), with the Converter's HDF disks and the free games or
demos distributed by scummvm.org. "Sound" means that Paula played
something within the first two and a half minutes.

  ScummVM        Day of the Tentacle: game, music and voices.
  ScummVM-v7     Full Throttle (demo): videos, iMuse audio.
  ScummVM-Sierra Sierra AGI demos (Police Quest...): PCjr sound;
                 King's Quest IV SCI, EcoQuest: PCjr sound;
                 The Adventures of Willy Beamish: starts (AdLib music).
  ScummVM-Fantasy Simon the Sorcerer (Amiga): music; (DOS) starts;
                 Elvira (Amiga): music; Flight of the Amazon Queen
                 (Amiga): sound; (DOS floppies): starts; free Italian
                 CD version: starts with Italian subtitles (speech
                 rebuilt by the Converter); Inherit the Earth (Amiga
                 AGA): graphics; The Legend of Kyrandia: PC speaker music.
  ScummVM-Europe Future Wars and Operation Stealth (Amiga): music;
                 Gobliiins (Amiga): music; (DOS): sound; Nippon Safes
                 (Amiga and DOS): starts, language menu including Italian;
                 Teen Agent: sound; Drascula with the audio tracks: music.
  ScummVM-Misc   Beneath a Steel Sky, Lure of the Temptress: start
                 (AdLib music); DreamWeb, Hugo, Bud Tucker, Soltys,
                 Return to Zork, Voyeur: sound; Sfinx: starts.
  ScummVM-90s    Sherlock Holmes: Serrated Scalpel, Amazon, Discworld:
                 start (AdLib/MIDI music); Duckman: sound.
  ScummVM-Ringworld Ringworld: starts.
  ScummVM-MADS   Rex Nebular: starts, with the PC speaker.

These do not work even in ScummVM for PC: the Blue Force demo (it looks
for BLUE.RLB), the Chewy demo and one of the Inherit the Earth demos (the
Converter or ScummVM tells you so). The Amiga demo of DreamWeb quits
immediately.

With 8 MB, the large games (Kyrandia 3, Simon the Sorcerer 2, the SCI1.1
games on CD) might not have enough memory: not tested.

Real MIDI (CAMD): it was given out as a separate test build, and the
people who tried it on their Amigas reported it working. Since then the
driver got two changes that have not been run with a MIDI device: the
notes are switched off and the driver is closed when a game stops with
an error, and a port named in ENV:DefMidiOut is read correctly. Tested
here: the tool types written by the Converter, the message when
camd.library is missing, a mistyped MUSIC_DRIVER. Not tested, for lack
of game files: the Amiga and Mac versions of the Sierra games, with or
without CAMD, and the look of the AGI games for Amiga, Apple IIgs,
Atari ST and Mac started from the "Play" icon (they now get their own
platform's colours, pointer and menus).

Apart from the CAMD test build, all the tests above were made under
emulation: please report any problems on real hardware, attaching
PROGDIR:scummvm.log (start with --debuglevel=1).


THANKS
------
- The ScummVM team, for ScummVM itself.
- NovaCoder, whose AGA port of ScummVM 1.6 (on Aminet) showed that it
  could be done. It was studied for ideas only, no code was taken.
- Mikael Kalms, whose chunky-to-planar routines are the reference on the
  Amiga. The c2p here is written from scratch but uses the same merge
  technique.
- Stefan "Bebbo" Franke for amiga-gcc and libnix, and the maintainers of
  the amigadev/crosstools image.
- Doug Lea (dlmalloc), Sean Barrett (stb_vorbis), David Reid (dr_mp3,
  dr_flac), Jean-loup Gailly and Mark Adler (zlib), Haruhiko Okumura
  (ar002, the LHA compression).
- Everyone in the Amiga community who tested the port and reported bugs.

LICENSE AND SOURCES
-------------------
ScummVM is copyrighted by its developers (see COPYRIGHT and AUTHORS) and
is free software distributed under the GNU GPL version 3 or later (see
COPYING). This port is distributed under the same license too; the
changes and the new files are copyright 2026 Danny Ghost. In Source/,
NOTICE.md lists the changes to ScummVM and the licenses of the
third-party components.

The corresponding sources are included in the Source/ drawer:
- patches/ : changes to the ScummVM 2026.4.0 code;
- src/     : the AmigaOS 3 AGA backend;
- installer/ : Install-ScummVM, the installer program on the floppies;
- variants.txt : the executables, their engines and their floppies;
- converter/ : the Converter, with the Windows user interface and the
  audio decoding libraries (third_party/);
- build.sh and toolchain.sh : rebuild these executables starting from the
  official ScummVM 2026.4.0 sources:
  https://downloads.scummvm.org/frs/scummvm/2026.4.0/scummvm-2026.4.0.zip
  SHA-256 575fef37a3358c09c7a54d6a585de51bc306ede7232bdf7139911f1a2a7c99ad
  (the same sources are at tag v2026.4.0 of github.com/scummvm/scummvm).

The games, Kickstart and Workbench are not included: they are protected
by copyright and you need your own original copies.
