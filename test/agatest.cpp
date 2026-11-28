// AGA screen test without ScummVM: 320xH screen opened like the backend
// does, RectFill on the left half, c2p on the right (8 planes only),
// LoadRGB32 palette, then wait.  Logs to PROGDIR:agatest.log.
// agatest [pal|ntsc|default] [exclusive 0|1] [seconds] [depth]   (default pal 1 10 8)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <exec/memory.h>
#include <graphics/gfxbase.h>
#include <graphics/modeid.h>
#include <intuition/intuition.h>
#include <intuition/screens.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
typedef unsigned char byte; typedef unsigned int uint32;
namespace AmigaAGA { void c2pRect(const byte *, int, byte *const[8], int, int, int, int, int); }
struct GfxBase *GfxBase; struct IntuitionBase *IntuitionBase;
static FILE *logf;
#define LOG(...) do { fprintf(logf, __VA_ARGS__); fflush(logf); } while (0)
int main(int argc, char **argv) {
	logf = fopen("PROGDIR:agatest.log", "a");
	const char *mode = argc > 1 ? argv[1] : "pal";
	int excl = argc > 2 ? atoi(argv[2]) : 1;
	int secs = argc > 3 ? atoi(argv[3]) : 10;
	int depth = argc > 4 ? atoi(argv[4]) : 8;
	GfxBase = (struct GfxBase *)OpenLibrary((CONST_STRPTR)"graphics.library", 39);
	IntuitionBase = (struct IntuitionBase *)OpenLibrary((CONST_STRPTR)"intuition.library", 39);
	ULONG before = GfxBase->ChipRevBits0;
	if (!(GfxBase->ChipRevBits0 & GFXF_AA_ALICE)) SetChipRev(SETCHIPREV_BEST);
	fprintf(logf, "chiprev %02lx -> %02x\n", (unsigned long)before, GfxBase->ChipRevBits0);
	int h = 256; ULONG id = PAL_MONITOR_ID | LORES_KEY;
	if (!strcmp(mode, "ntsc")) { h = 200; id = NTSC_MONITOR_ID | LORES_KEY; }
	if (!strcmp(mode, "default")) { h = 256; id = LORES_KEY; }
	LOG("mode %s id %08lx avail %ld excl %d depth %d DisplayFlags %04x ChipRev %02x\n", mode, (unsigned long)id, (long)ModeNotAvailable(id), excl, depth, GfxBase->DisplayFlags, GfxBase->ChipRevBits0);
	struct TagItem tags[] = { {SA_Width, 320}, {SA_Height, (ULONG)h}, {SA_Depth, (ULONG)depth}, {SA_DisplayID, id},
		{SA_Type, CUSTOMSCREEN}, {SA_Quiet, TRUE}, {SA_ShowTitle, FALSE}, {SA_Exclusive, (ULONG)excl},
		{SA_Title, (ULONG)"agatest"}, {TAG_DONE, 0} };
	struct Screen *scr = OpenScreenTagList(NULL, tags);
	LOG("screen %p\n", (void *)scr);
	if (!scr) return 20;
	struct BitMap *bm = scr->RastPort.BitMap;
	LOG("bitmap %p depth %d bpr %d planes %p %p rows %d flags %08lx\n", (void *)bm, bm->Depth, bm->BytesPerRow,
		(void *)bm->Planes[0], (void *)bm->Planes[1], bm->Rows, (unsigned long)GetBitMapAttr(bm, BMA_FLAGS));
	// palette: 0 black, 1..255 rainbow-ish
	static ULONG tab[1 + 256 * 3 + 1];
	tab[0] = ((ULONG)(1 << depth) << 16);
	tab[1 + (1 << depth) * 3] = 0;
	for (int i = 0; i < 256; i++) { tab[1+i*3] = (ULONG)((i * 7) & 255) * 0x01010101UL; tab[2+i*3] = (ULONG)((i * 3) & 255) * 0x01010101UL; tab[3+i*3] = (ULONG)(255 - i) * 0x01010101UL; }
	tab[1] = tab[2] = tab[3] = 0;
	LoadRGB32(&scr->ViewPort, tab);
	// left: OS drawing
	for (int i = 0; i < 16; i++) { SetAPen(&scr->RastPort, depth == 8 ? i * 16 + 1 : (i % ((1 << depth) - 1)) + 1); RectFill(&scr->RastPort, 0, i * (h / 16), 159, (i + 1) * (h / 16) - 1); }
	// right: c2p from a chunky buffer
	byte *chunky = (byte *)AllocVec(320 * h, MEMF_ANY | MEMF_CLEAR);
	for (int y = 0; y < h; y++) for (int x = 160; x < 320; x++) chunky[y * 320 + x] = (byte)(x + y);
	byte *planes[8]; for (int i = 0; i < 8; i++) planes[i] = (byte *)bm->Planes[i];
	if (depth == 8) AmigaAGA::c2pRect(chunky, 320, planes, bm->BytesPerRow, 160, 0, 160, h);
	ScreenToFront(scr);
	LOG("drawn; front %s; waiting %d s\n", IntuitionBase->FirstScreen == scr ? "ours" : "other", secs);
	Delay(secs * 50);
	CloseScreen(scr); FreeVec(chunky);
	LOG("done\n");
	return 0;
}
