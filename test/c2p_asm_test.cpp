// 68020 test (run under vamos or on an Amiga): amigaC2P020 must produce the
// same bitplanes as the C reference c2pRect, for full screens, sub-rects
// and both separate and interleaved plane layouts.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef unsigned char byte; typedef unsigned int uint32;
namespace AmigaAGA { void c2pRect(const byte *, int, byte *const[8], int, int, int, int, int); }
extern "C" void amigaC2P020(const byte *src, byte *plane0, uint32 delta, int groups, int rows, int srcMod, int dstMod);
static unsigned seed = 12345;
static unsigned rnd() { seed = seed * 1103515245u + 12345u; return seed >> 8; }
static int run(int W, int H, bool interleaved, int x, int y, int w, int h) {
	const int bpr = W / 8, planeSize = bpr * H;
	byte *chunky = (byte *)malloc(W * H);
	byte *refBlock = (byte *)malloc(planeSize * 8), *asmBlock = (byte *)malloc(planeSize * 8);
	for (int i = 0; i < W * H; i++) chunky[i] = (byte)rnd();
	memset(refBlock, 0x5A, planeSize * 8); memset(asmBlock, 0x5A, planeSize * 8);
	byte *refPlanes[8]; int rowMod, delta;
	if (interleaved) { delta = bpr; rowMod = bpr * 8; } else { delta = planeSize; rowMod = bpr; }
	for (int p = 0; p < 8; p++) refPlanes[p] = refBlock + p * delta;
	AmigaAGA::c2pRect(chunky, W, refPlanes, rowMod, x, y, w, h);
	amigaC2P020(chunky + y * W + x, asmBlock + y * rowMod + x / 8, delta, w / 32, h, W - w, rowMod - w / 8);
	int bad = memcmp(refBlock, asmBlock, planeSize * 8) != 0;
	printf("%dx%d %s rect %d,%d %dx%d: %s\n", W, H, interleaved ? "interleaved" : "separate", x, y, w, h, bad ? "MISMATCH" : "ok");
	free(chunky); free(refBlock); free(asmBlock);
	return bad;
}
int main() {
	int bad = 0;
	bad += run(320, 256, false, 0, 0, 320, 256);
	bad += run(320, 256, true, 0, 0, 320, 256);
	bad += run(320, 256, false, 64, 28, 192, 200);
	bad += run(320, 256, true, 32, 3, 96, 17);
	bad += run(320, 200, false, 288, 199, 32, 1);
	printf(bad ? "FAIL\n" : "ALL OK\n");
	return bad;
}
