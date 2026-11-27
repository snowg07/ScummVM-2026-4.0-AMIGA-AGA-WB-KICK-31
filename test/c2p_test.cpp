// Host unit test: AmigaAGA::c2pRect vs. naive per-pixel chunky-to-planar.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
typedef uint8_t byte; typedef uint32_t uint32;
namespace AmigaAGA { void c2pRect(const byte*, int, byte* const[8], int, int, int, int, int); }

static uint32 bswap(uint32 v) { return __builtin_bswap32(v); }

int main() {
	const int W = 320, H = 256, BPR = W / 8;
	static byte chunky[W * H];
	static byte planesA[8][BPR * H], planesB[8][BPR * H];
	srand(1234);
	for (int i = 0; i < W * H; i++) chunky[i] = rand() & 0xff;
	// The C code reads/writes 32-bit words in big-endian order (m68k). On the
	// little-endian host, emulate it by byte-swapping the chunky input per
	// long and the planar output per long.
	static byte chunkyBE[W * H];
	for (int i = 0; i < W * H; i += 4) { uint32 v; memcpy(&v, chunky + i, 4); v = bswap(v); memcpy(chunkyBE + i, &v, 4); }
	byte *pa[8]; for (int p = 0; p < 8; p++) { pa[p] = planesA[p]; memset(planesA[p], 0, sizeof(planesA[p])); }
	// full screen plus a sub-rectangle
	AmigaAGA::c2pRect(chunkyBE, W, pa, BPR, 0, 0, W, H);
	for (int p = 0; p < 8; p++) for (int i = 0; i < BPR * H; i += 4) { uint32 v; memcpy(&v, planesA[p] + i, 4); v = bswap(v); memcpy(planesA[p] + i, &v, 4); }
	memset(planesB, 0, sizeof(planesB));
	for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
		byte c = chunky[y * W + x];
		for (int p = 0; p < 8; p++) if (c & (1 << p)) planesB[p][y * BPR + x / 8] |= 0x80 >> (x & 7);
	}
	int bad = 0;
	for (int p = 0; p < 8; p++) if (memcmp(planesA[p], planesB[p], BPR * H)) { printf("plane %d differs\n", p); bad++; }
	// sub-rectangle: only that area must be written
	for (int p = 0; p < 8; p++) { pa[p] = planesA[p]; memset(planesA[p], 0xAA, sizeof(planesA[p])); }
	AmigaAGA::c2pRect(chunkyBE, W, pa, BPR, 64, 10, 96, 20);
	for (int p = 0; p < 8; p++) for (int y = 0; y < H; y++) for (int bx = 0; bx < BPR; bx += 4) {
		bool inside = y >= 10 && y < 30 && bx * 8 >= 64 && bx * 8 < 160;
		uint32 v; memcpy(&v, planesA[p] + y * BPR + bx, 4); v = bswap(v);
		uint32 ref; memcpy(&ref, planesB[p] + y * BPR + bx, 4);
		if (inside ? (v != ref) : (v != 0xAAAAAAAA)) { bad++; if (bad < 5) printf("rect mismatch p%d y%d bx%d\n", p, y, bx); }
	}
	printf(bad ? "FAIL (%d)\n" : "OK: c2p matches reference (full screen + sub-rect)\n", bad);
	return bad != 0;
}
