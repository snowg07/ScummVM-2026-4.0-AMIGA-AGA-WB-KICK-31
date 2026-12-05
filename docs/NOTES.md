# Notes

Things found along the way that are not obvious from the code.

## Kickstart 3.1 math library
`mathieeesingbas.library` V40 in the A1200 ROM is broken on machines without an FPU: `IEEESPMul` and `IEEESPDiv` point into the vector table itself and crash with guru 8000000B. `amigaaga-mathfix` patches the two vectors with software routines at startup and puts them back on exit. Details in [verification.md](verification.md).

## Memory (8 MB Fast)
- `-Os` everywhere, `-O2` only for the hot files listed in `amigaaga.mk`. The v7 executable went from 5.15 to 3.9 MB.
- dlmalloc on top of `AllocMem` segments. libnix's malloc over exec `Allocate()` took more than half of the startup time.
- Rebel Assault is left out of the v7 build (-0.38 MB).
- The v7 resource cache is a quarter of the free memory at startup (`amiga_resource_cache`), not a fixed 6 MB.
- Big audio buffers go to Chip RAM so the video codecs keep the Fast RAM.
- The Dig demo still runs out of memory after the intro with 8 MB: its music is a single 2.4 MB `SOUN` resource loaded in one go. The full game streams from the `.BUN` files instead.

## Speed (68020 at 14 MHz)
- c2p only for the 32x8 tiles that really changed (compared while copying), in 68020 asm. A full 320x200 frame is about 105 ms.
- `memcpy`/`memset` written for the 68020. libnix's ones always went through `CopyMem`, 15% of the time in videos.
- iMuse Digital mixes at 11025 Hz, the rate Paula plays at, also in the path Full Throttle and the Dig demo use. `dimuse_sample_rate=22050` goes back to the original rate.
- codec37 (both demos) in assembly, and the SMUSH frame is only copied out of the codec buffer when something draws over it. Full Throttle demo: from about 3.8 to 5.4 decoded frames per second.
- `isDebugChannelEnabled()` returns at once when no channel was ever enabled. SCUMM calls it on every variable access, about 4% of the time in v6 games.
- SCUMM: `debugC()` for the opcodes and the variables is not called at all unless its channel is on or the debug level is 9 or more (looked up once per frame); the call and its arguments were about 12% of the time in The Black Hole. `executeOpcode()` skips the `isValid()` virtual call. `resetActorBgs()` and the redraw plan walk the usage bits of a strip instead of asking for every actor of the game (40 strips times 29 actors, about 6% of the time).
- `READ_UINT16/32()` and `WRITE_UINT16/32()` of `common/endian.h` go through packed structs. The m68k gcc 16 of the toolchain builds such a long from four byte loads (36 instructions to compare two longs), and `READ_BE_*` are those functions on a big endian host, `READ_LE_*` the same plus a byte swap. With `AMIGAAGA` and `__mc68020__` they are plain `may_alias` accesses, one `move` each. The costume tests build their C variant with `-m68000` and keep the packed structs.
- SCUMM, from the same profile: `copy8Col()` copies two longs per row instead of calling `memcpy()` for 8 bytes (`resetBackground()` comes there for every strip of every actor redrawn); `amigaNextActorInStrip()` finds the next bit with `bfffo`; `debugC(DEBUG_RESOURCE)` in `getResourceAddress()`, `ensureResourceLoaded()` and `findResource()` is skipped like the ones of the opcodes (`getMaskBuffer()` asks for a resource address for every limb); the shadow table is compared by longs and the colour set of an actor is closed under the table by following it from each colour. About 10% together in the first room of The Black Hole.
- `updateScreen()` summed the game screen, the chunky buffer and a bitplane every 200 frames for a trace line, whatever the debug level: 0.3 s each time on a 68020. Debug level 5 and up only.
- The Black Hole, the same four minutes of scripted play after the intro (random walking and clicking), 68020 at 14 MHz: 154 ms per frame before the same-picture check and the interpreter changes, 76 after. The runs do not see the same frames (a faster game gets further), so this is an average over what each one reached.
- No cache of decoded costume cels. After the changes above, drawing the characters is 13 to 18% of the time in The Black Hole (`amigaCostumeColumn_020` plus the scaled decoders), and a masked copy from a cache would still cost a part of that: at most about a tenth of the frame time to gain, for 128 to 256 KB of memory and a second drawing path to keep pixel-exact with the first. The script interpreter, c2p and the ROM calls are each as large.
- The first start of a game went from 105 s to under 4 s: no BDF font scaling in soft-float, dlmalloc, GUI theme loaded only when the menu is opened.

## Partial actor redraw (SCUMM v6, classic costumes)
`setActorRedrawFlags()` flags every actor that shares an 8 pixel strip with anything else, in every frame: background back under all of it, whole costume again. `amigaaga-actor-redraw.cpp` redoes only the strips where something changed and draws the unchanged actors clipped to those strips, in the usual order. Things that had to be right for the picture to stay identical:
- An actor is "unchanged" only if it was checked or fully drawn in the frame before. Whatever happened while it was left alone (another actor drawn over it, a fade, a mask plane cleared by a script) ends in a stock redraw.
- Clipping a limb to strips: the first column inside the clip can depend on a run that started in the skipped columns, and a scaled limb can draw two cel columns on the same screen column. `test/run_costume_clip_test.sh` draws random limbs whole and clipped and compares every pixel.
- A scaled limb cut by the side its columns start from, whose first column on the screen is more than 127 cel columns from the actor's position, has its scale index outside the table there (reachable: -321 to 576). The loops of `paintCelByleRLECommon()` that work out the rectangle wrap the index, and the decoders wrap it from their second step on, but the first step reads `scaleTable[index]` as it is: in this executable two padding bytes and then code of cursor.cpp after the table, other tables of costume.cpp before it. A draw in strips cannot repeat that, and the rectangle given to `markRectAsDirty()` is not the one drawn. The index is wrapped when it is stored, for whole and clipped draws alike: the one place where the whole draw is not the stock one.
- Scale 255 across only (kernel function 107 on an actor that ignores boxes; `setupActorScale()` sets both) with the limb over the top or the bottom: that decoder steps on every column, while the skip counts follow the table, whose entry 255 never steps. The limb comes out a column wider than its rectangle, at the far side a pixel into the next row. No clip does that, so the draw sets `_amigaWholeOnly` and such an actor is never an unchanged one.
- `run_costume_clip_test.sh`, for these two: the scale table sits between two blocks of bytes that are 0 for one whole draw and 255 for a second one, and no limb may change with them; the clipped draws go onto the bare background, so a column written outside the clip shows; the flag has to be raised for the second kind and for little else.
- Shadow pixels (palette entry 13) are drawn as `shadowTable[pixel under it]`, and colour cycling changes the table in about a third of the frames. Each actor keeps the set of colours found under its shadow limbs; a table change counts only if it touches that set.
- Text and boxes are written over actors with no usage bit: the dirty rows of the virtual screen tell where.
- Two unchanged actors that swap places in the draw order make the frame a stock one.
- The engine also asks for redraws that change nothing: an animation that steps to the same picture, and every frame for a costume cut by a side of the screen (`drawActorCostume()` sets `_needRedraw` again). The plan makes a dry run of such an actor and compares a signature of everything its limbs are drawn from (cel, place, scale, mirroring, columns skipped at the screen side, palette, shadow mode, clipping plane) with the signature of its last full draw. If they are equal the actor is an unchanged one. `_needRedraw` is given back at the end of the same frame: `o6_wait` reads it and it goes into saved games. Hiding an actor, and a frame with no actor in the room, break the chain, so an actor that comes back is always drawn.
`amiga_actor_redraw=2` redraws the stock way on top of every frame and compares; it was run over the intro and over random walks in The Black Hole (about 100,000 frames, 45,000 of them on the final code, no difference).

## Frame skip (SCUMM v6, classic costumes)
- `scummLoop(delta)` gets the length the game asks for (`VAR_TIMER_NEXT`), not the time that went by, and `waitForTimer()` drops whatever a frame took beyond it. A slow machine plays in slow motion: walks, animations, script delays. The Black Hole runs at 2 jiffies per frame (33.9 ms).
- A frame that is not drawn is a whole frame for the game. It leaves out `setActorRedrawFlags()`, `resetActorBgs()`, the draws of `processActors()` (the animations are stepped, in draw order), the blast objects and `drawDirtyScreenParts()`. `scummLoop_handleDrawing()` runs: background and objects change in the virtual screen. Every request stays where the engine keeps it (`_needBgReset`, usage bits, dirty rows) and the next drawn frame does them together, like the requests a script makes in one frame.
- `_needRedraw` is seen by scripts (`o6_wait`, wait for animation), so the undrawn frame leaves it as a draw would (off, or on for a costume cut by a side of the screen) and keeps the request in `Actor::_amigaSkippedRedraw`. The game logic is the same frame for frame; what is one frame old after an undrawn frame is what describes the picture on the screen: the actor usage bits, `_top`/`_bottom`, the actor pixels read by `o6_getPixel`.
- "Object drawn" (`USAGE_BIT_DIRTY`) becomes "background restored" on the strips of an undrawn frame: `redrawBGAreas()` redraws the background wherever it finds the first one, and `resetActorBgs()`, which clears it, has not run.
- Always drawn: `_fullRedraw`, `_doEffect`, screen faded out, camera moved in the frame, room 0. A banner, the game's menu or a fade asked by a script (kernel function 5, room fade 0) copy or wipe the virtual screen outside the frame: `amigaFlushSkippedFrame()` draws the actors first, without stepping the animations again.
- When: `amigaFrameSkipTick()` before the wait of the main loop adds up what the frames took beyond their time (two frames at most, the rest is lost as before); frames go undrawn while more than half a frame is owed, and a frame that ends early gives the debt back through a shorter wait. The game never runs faster than its own pace. Every eighth run of undrawn frames starts one frame later, so that an animation of two pictures is not always caught on the same one.
- `amiga_frame_skip` (0 to 3, default 1). Negative: that many undrawn frames after every drawn one whatever the timing, for tests; with `amiga_actor_redraw=2` every drawn frame is still compared with a stock redraw. Run that way over the test plays of The Black Hole and Day of the Tentacle (8,500 and 11,300 frames, half of them undrawn): no difference.
- The Black Hole, four minutes of test play on a 68020 at 14 MHz: 77.5 ms per game frame without, 57.6 with one frame (89.6 ms per drawn frame, against 77.5). With two the run reached heavier scenes and gave 62, at 4 to 5 pictures per second in those: not the default. The heaviest scenes stay at about 100 ms per game frame with one, so an undrawn frame is far from free there (scripts, background).
- Day of the Tentacle also runs at 2 jiffies per frame. Five minutes of test play after the intro, same machine: 83.2 ms per game frame without, 58.0 with one frame (94.9 ms per drawn frame).
- Not skipped yet: frames in which the camera moves (the plan's correction for rows written before a scroll covers one frame).

## Costume decoding (SCUMM)
`byleRLEDecodeFast()` picks a decoder by shadow mode, scaling and whether the limb fits in the clip. `amigaaga-costume-scaled.h` replaces the ones for the two common shadow modes (none, and the shadow table of v5/v6) with one method: a table that says how many destination rows the source rows 0..r-1 use, built once per limb, and a 68020 loop that draws a column run by run. Scaling and the vertical clip are both just rows that use no destination row, so the same loop draws scaled limbs, unscaled ones and the ones cut by the top or the bottom of the screen. The original decoders do not all agree on what a scale of 255 means (the scaled ones look it up in the table, the generic loop keeps every row): each path keeps the behaviour of the function it replaces. `test/run_costume_test.sh` and `test/run_costume_decode_test.sh` compare with the original code on random limbs, on a 68020 (asm) and a 68000 (C).

## Screen shake
`setShakePos()` used to mark the whole screen dirty: a full c2p, about 150 ms, at every step, and SCUMM steps 30 times per second. Now the screen is opened on a bitmap of our own (`SA_BitMap`) that has 8 black rows below the displayed ones; a shake that moves the picture up by 1 to 8 rows and not sideways sets `RasInfo->RyOffset` and calls `ScrollVPort()` (about 4 ms: only the bitplane pointers in the copper list change). Any other shake is drawn as before.
- An Intuition screen taller than its display clip with `ScreenPosition()` also works, but each move rebuilds the display and takes 16-49 ms; and on PAL the viewport shows the extra rows, so a `ScrollVPort()` on that screen shows what lies after the bitmap.
- AROS shows a custom bitmap but its `ScrollVPort()` ignores the RasInfo offsets: there the shake stays drawn (`FindResident("aros.library")`).

## Resource cache (SCUMM up to v6)
The 550000 byte limit is a problem only for a game that needs more than that at once. The Black Hole does: `expireResources()` ran at every `createResource()`, freed one or two small resources (scripts, sounds) and the game loaded them again a moment later, with a scan of the whole resource table each time. A PC never notices. The profile showed it as `ObtainSemaphore`/`ReleaseSemaphore` (40% of the time, from `increaseResourceCounters()` locking per entry) and `ScummFile::read`.

## Audio
Paula is refilled by a separate process ("ScummVM audio", priority 5) waiting on the `audio.device` reply. Before, refills only happened when the main loop called `update()`, and heavy scenes (up to 470 ms between calls) ran the buffers dry. Buffers are 2048 samples. `amiga_audio_task=false` goes back to polling.

MIDI out: ScummVM's CAMD driver (`backends/midi/camd.cpp`, written for AmigaOS 4 and MorphOS) is built for AmigaOS 3 too. The NDK inlines call through a global `CamdBase`, which the driver keeps equal to its own `_CamdBase` while it is open; `closeAll()` no longer flushes a node that `CreateMidi()` never made. It is linked into all nine executables (about 2 KB) and only opens `camd.library` when `music_driver=camd` is chosen. From Workbench the Play icon's tool types `MUSIC_DRIVER` and `NATIVE_MT32` become `--music-driver=` and `--native-mt32`/`--no-native-mt32`: command line options live in the transient domain, so they win over scummvm.ini and over the per-engine music defaults (`amigaaga-gamedefaults.cpp` leaves a user's choice alone).

`error()`: `Engine` does not install ScummVM's error handler, the one that starts the text debugger. Its console waits for input on the Shell (there is none from Workbench) behind the game screen, so the game looked frozen. `messageBox()` shows nothing for errors either: `fatalError()` comes next, closes the screen and shows the requester there.

## Workbench start
libnix passes `argc == 0` and the WBStartup message. `main()` builds a fake argv: with a project icon whose default tool is ScummVM (the Converter's "Play" icon) or a drawer shift-clicked together with ScummVM, it becomes `--path=<drawer> --auto-detect`. A relative default tool such as `ScummVM/ScummVM-Misc` is resolved from the project's drawer by Workbench 3.1, which is what the standalone LHA relies on.

## Long paths and Lock()
`Lock(path.c_str(), ...)` on a temporary string breaks with the `<proto/dos.h>` inline macros: the temporary dies before the call. Up to 23 characters the string lives inside the object and it works by luck, longer paths are on the heap, already freed, and `Lock()` gets an empty name (so it locks the current directory). Fixed with named locals in `amigaos3-fs.cpp`.

## Out of memory
ScummVM is built without exceptions, but libstdc++'s `operator new` still throws `std::bad_alloc`, and the default `abort()` skips the exit list: audio process left running, screen open, memory lost. `std::set_terminate()` now goes through `fatalError()`.

## FS-UAE
With a host folder as hard disk, FS-UAE sometimes loses the completion of a DOS packet under heavy host load and the emulated program stalls for seconds (or for good). It has nothing to do with ScummVM. Use HDF images for long tests.

## Measurements
FS-UAE, cycle-exact A1200, 68020 at 14 MHz, 8 MB Fast, Kickstart and Workbench 3.1:
- normal scenes 15-20 updates per second, full-screen redraws 3-4 fps;
- Full Throttle demo (`DEMO-PTA.SAN`, 909 frames, 10 fps nominal): 909 frames in about 170 s;
- The Dig demo (`DEMOFRNT.SAN`, 985 frames, 15 fps nominal): 985 frames in about 182 s;
- first opening of the ScummVM menu: about 25 s (theme parsing).
