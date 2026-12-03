// 68020 test, vamos or a real Amiga: amigaCopyRectTiles_020 against the C
// logic it replaced, on random rects, chunk layouts and dirty flags.
// Built and run by run_copyrow_test.sh.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef unsigned char byte;
typedef short int16;
struct AmigaAGACopyChunk { int16 off, len, col; };
extern "C" int amigaCopyRectTiles_020(byte *dst, const byte *src, int dstPitch, int srcPitch, int rows,
									  const AmigaAGACopyChunk *chunks, int numChunks, byte *dirty,
									  int tileRow, int tileH, int dirtyPitch);

static unsigned seed = 4242;
static unsigned rnd() { seed = seed * 1103515245u + 12345u; return seed >> 8; }
static int rndRange(int lo, int hi) { return lo + (int)(rnd() % (unsigned)(hi - lo + 1)); }

// the C version of copyRectToScreen's inner loop, before the assembly
static bool copyIfChanged(byte *dst, const byte *src, int len) {
	int i = 0;
	while (i < len && src[i] == dst[i])
		++i;
	if (i == len)
		return false;
	memcpy(dst + i, src + i, len - i);
	return true;
}
static int refRow(byte *dst, const byte *src, const AmigaAGACopyChunk *chunks, int n, byte *dirtyRow) {
	int any = 0;
	for (int i = 0; i < n; i++) {
		const AmigaAGACopyChunk &c = chunks[i];
		if (c.col < 0 || dirtyRow[c.col]) {
			memcpy(dst + c.off, src + c.off, c.len);
		} else if (copyIfChanged(dst + c.off, src + c.off, c.len)) {
			dirtyRow[c.col] = 1;
			any = 1;
		}
	}
	return any;
}

enum { kW = 400, kTile = 32, kRows = 24, kSrcPitch = 416, kDirtyPitch = 12, kTileRows = kRows + 1 };
static byte s_src[kSrcPitch * kRows], s_ref[kW * kRows], s_new[kW * kRows];
static byte s_dirtyRef[kTileRows * kDirtyPitch], s_dirtyNew[kTileRows * kDirtyPitch];

int main(int argc, char **argv) {
	const int cases = argc > 1 ? atoi(argv[1]) : 5000;
	int bad = 0;
	for (int n = 0; n < cases && bad < 5; n++) {
		// a rect [x, x + w) x rows of the game screen with the game at offX on a 320 screen
		const int x = rndRange(0, 300), w = rndRange(1, 320 - x + 20);
		const int rows = rndRange(0, 3) ? rndRange(1, 8) : rndRange(1, kRows);
		const int offX = rndRange(0, 3) ? 0 : rndRange(-40, 40);
		const int tileH = rndRange(0, 3) ? 8 : rndRange(1, 8);
		const int tileRow = rndRange(0, tileH - 1);
		AmigaAGACopyChunk chunks[14];
		int numChunks = 0;
		for (int gx = x; gx < x + w;) {
			const int sx = gx + offX;
			int end, col = -1;
			if (sx < 0) {
				end = x + w < -offX ? x + w : -offX;
			} else if (sx >= 320) {
				end = x + w;
			} else {
				col = sx / kTile;
				end = x + w < (col + 1) * kTile - offX ? x + w : (col + 1) * kTile - offX;
			}
			chunks[numChunks].off = gx - x;
			chunks[numChunks].len = end - gx;
			chunks[numChunks].col = col;
			numChunks++;
			gx = end;
		}
		// dst mostly equal to src, a few differences; the whole buffers are
		// compared, so writes outside the rect show up too
		for (int i = 0; i < kSrcPitch * kRows; i++)
			s_src[i] = (byte)rnd();
		for (int r = 0; r < kRows; r++)
			for (int i = 0; i < kW; i++)
				s_ref[r * kW + i] = s_new[r * kW + i] = (byte)(i < w ? s_src[r * kSrcPitch + i] : rnd());
		const int diffs = rndRange(0, 3) == 0 ? 0 : rndRange(1, 6);
		for (int d = 0; d < diffs; d++) {
			const int at = rndRange(0, rows - 1) * kW + rndRange(0, w - 1);
			s_ref[at] = s_new[at] = (byte)(s_ref[at] ^ (1 + rndRange(0, 254)));
		}
		for (int i = 0; i < kTileRows * kDirtyPitch; i++)
			s_dirtyRef[i] = s_dirtyNew[i] = rndRange(0, 4) == 0;

		int r1 = 0, phase = tileRow;
		byte *dirtyRow = s_dirtyRef;
		for (int r = 0; r < rows; r++) {
			r1 |= refRow(s_ref + r * kW, s_src + r * kSrcPitch, chunks, numChunks, dirtyRow);
			if (++phase == tileH) {
				phase = 0;
				dirtyRow += kDirtyPitch;
			}
		}
		const int r2 = amigaCopyRectTiles_020(s_new, s_src, kW, kSrcPitch, rows, chunks, numChunks, s_dirtyNew,
											  tileRow, tileH, kDirtyPitch);
		if (memcmp(s_ref, s_new, sizeof(s_ref)) || memcmp(s_dirtyRef, s_dirtyNew, sizeof(s_dirtyRef)) ||
			(r1 != 0) != (r2 != 0)) {
			printf("case %d: x %d w %d rows %d offX %d tile %d/%d chunks %d diffs %d: MISMATCH (ret %d/%d)\n", n, x,
				   w, rows, offX, tileRow, tileH, numChunks, diffs, r1, r2);
			bad++;
		}
	}
	printf("%d rects, %d different\n%s\n", cases, bad, bad ? "FAILED" : "OK");
	return bad ? 1 : 0;
}
