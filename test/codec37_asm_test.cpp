// 68020 test (run under vamos or on an Amiga): smushCodec37Proc_020
// (engines/scumm/smush/codec37m68k.S) must produce the same frame as the C
// proc3/proc4 With/WithoutFDFE() of codec37.cpp, copied here verbatim
// (non-aligned macro variant, as on the 68020). Random code streams with all
// block types (proc4 runs too), random motion tables, several frame sizes.
//
// m68k-amigaos-g++ -m68020 -msoft-float -mcrt=nix20 -O2 codec37_asm_test.cpp codec37m68k.S
// vamos -C 68020 a.out
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef unsigned char byte;
typedef unsigned short uint16;
typedef unsigned int uint32;
typedef short int16;
typedef int int32;

extern "C" void smushCodec37Proc_020(byte *dst, const byte *src, int32 nextOffs, int32 bw, int32 bh,
									 int32 pitch, const int16 *offsetTable, int32 mode);

#define DECLARE_LITERAL_TEMP(v) uint32 v
#define READ_LITERAL_PIXEL(src, v) do { v = *src++; v += (v << 8) + (v << 16) + (v << 24); } while (0)
#define READ_LITERAL_2PIXEL(src, v) do { v = *src | (*src << 8); src++; } while (0)
#define WRITE_4X1_LINE(dst, v) *(uint32 *)(dst) = v
#define COPY_4X1_LINE(dst, src) *(uint32 *)(dst) = *(const uint32 *)(src)
#define WRITE_2X1_LINE(dst, v) *(uint16 *)(dst) = v

#define LITERAL_4X4(src, dst, pitch) do { int x; DECLARE_LITERAL_TEMP(t); READ_LITERAL_PIXEL(src, t); \
	for (x = 0; x < 4; x++) { WRITE_4X1_LINE(dst + pitch * x, t); } dst += 4; } while (0)
#define LITERAL_2X2(src, dst, pitch) do { uint16 p1, p2, p3, p4; \
	READ_LITERAL_2PIXEL(src, p1); READ_LITERAL_2PIXEL(src, p2); READ_LITERAL_2PIXEL(src, p3); READ_LITERAL_2PIXEL(src, p4); \
	WRITE_2X1_LINE(dst, p1); WRITE_2X1_LINE(dst + pitch, p1); WRITE_2X1_LINE(dst + 2, p2); WRITE_2X1_LINE(dst + pitch + 2, p2); \
	WRITE_2X1_LINE(dst + pitch * 2, p3); WRITE_2X1_LINE(dst + pitch * 2 + 2, p4); WRITE_2X1_LINE(dst + pitch * 3, p3); \
	WRITE_2X1_LINE(dst + pitch * 3 + 2, p4); dst += 4; } while (0)
#define LITERAL_4X1(src, dst, pitch) do { int x; DECLARE_LITERAL_TEMP(t); for (x = 0; x < 4; x++) { \
	READ_LITERAL_PIXEL(src, t); WRITE_4X1_LINE(dst + pitch * x, t); } dst += 4; } while (0)
#define LITERAL_1X1(src, dst, pitch) do { int x; for (x = 0; x < 4; x++) { COPY_4X1_LINE(dst + pitch * x, src); src += 4; } dst += 4; } while (0)
#define COPY_4X4(dst2, dst, pitch) do { int x; for (x = 0; x < 4; x++) { COPY_4X1_LINE(dst + pitch * x, dst2 + pitch * x); } dst += 4; } while (0)

static int16 *_offsetTable;

static void proc3WithFDFE(byte *dst, const byte *src, int32 nextOffs, int bw, int bh, int pitch) {
	do {
		int32 i = bw;
		do {
			int32 code = *src++;
			if (code == 0xFD) {
				LITERAL_4X4(src, dst, pitch);
			} else if (code == 0xFE) {
				LITERAL_2X2(src, dst, pitch);
			} else if (code == 0xFF) {
				LITERAL_1X1(src, dst, pitch);
			} else {
				byte *dst2 = dst + _offsetTable[code] + nextOffs;
				COPY_4X4(dst2, dst, pitch);
			}
		} while (--i);
		dst += pitch * 3;
	} while (--bh);
}

static void proc3WithoutFDFE(byte *dst, const byte *src, int32 nextOffs, int bw, int bh, int pitch) {
	do {
		int32 i = bw;
		do {
			int32 code = *src++;
			if (code == 0xFF) {
				LITERAL_1X1(src, dst, pitch);
			} else {
				byte *dst2 = dst + _offsetTable[code] + nextOffs;
				COPY_4X4(dst2, dst, pitch);
			}
		} while (--i);
		dst += pitch * 3;
	} while (--bh);
}

static void proc4WithFDFE(byte *dst, const byte *src, int32 nextOffs, int bw, int bh, int pitch) {
	do {
		int32 i = bw;
		do {
			int32 code = *src++;
			if (code == 0xFD) {
				LITERAL_4X4(src, dst, pitch);
			} else if (code == 0xFE) {
				LITERAL_4X1(src, dst, pitch);
			} else if (code == 0xFF) {
				LITERAL_1X1(src, dst, pitch);
			} else if (code == 0x00) {
				int32 length = *src++ + 1;
				for (int32 l = 0; l < length; l++) {
					byte *dst2 = dst + nextOffs;
					COPY_4X4(dst2, dst, pitch);
					i--;
					if (i == 0) {
						dst += pitch * 3;
						bh--;
						i = bw;
					}
				}
				if (bh == 0) {
					return;
				}
				i++;
			} else {
				byte *dst2 = dst + _offsetTable[code] + nextOffs;
				COPY_4X4(dst2, dst, pitch);
			}
		} while (--i);
		dst += pitch * 3;
	} while (--bh);
}

static void proc4WithoutFDFE(byte *dst, const byte *src, int32 nextOffs, int bw, int bh, int pitch) {
	do {
		int32 i = bw;
		do {
			int32 code = *src++;
			if (code == 0xFF) {
				LITERAL_1X1(src, dst, pitch);
			} else if (code == 0x00) {
				int32 length = *src++ + 1;
				for (int32 l = 0; l < length; l++) {
					byte *dst2 = dst + nextOffs;
					COPY_4X4(dst2, dst, pitch);
					i--;
					if (i == 0) {
						dst += pitch * 3;
						bh--;
						i = bw;
					}
				}
				if (bh == 0) {
					return;
				}
				i++;
			} else {
				byte *dst2 = dst + _offsetTable[code] + nextOffs;
				COPY_4X4(dst2, dst, pitch);
			}
		} while (--i);
		dst += pitch * 3;
	} while (--bh);
}

static unsigned seed = 4711;
static unsigned rnd() { seed = seed * 1103515245u + 12345u; return seed >> 8; }

static int run(int width, int height, bool fdfe, int maxMotion, bool proc4 = false) {
	const int bw = (width + 3) / 4, bh = (height + 3) / 4, pitch = bw * 4;
	const int frame = pitch * bh * 4;
	const int margin = (maxMotion + 4) * pitch + 64;
	// Two frames with margins around them, like _deltaBufs[0/1] in _deltaBuf
	const int total = margin + frame + margin + frame + margin;
	byte *refBuf = (byte *)malloc(total), *asmBuf = (byte *)malloc(total);
	for (int i = 0; i < total; i++)
		refBuf[i] = (byte)rnd();
	memcpy(asmBuf, refBuf, total);
	byte *refCur = refBuf + margin, *refPrev = refCur + frame + margin;
	byte *asmCur = asmBuf + margin;
	const int32 nextOffs = refPrev - refCur;

	// Motion table: offsets inside +-maxMotion rows, any column alignment
	for (int i = 0; i < 255; i++) {
		const int dy = (int)(rnd() % (2 * maxMotion + 1)) - maxMotion;
		const int dx = (int)(rnd() % 61) - 30;
		_offsetTable[i] = (int16)(dy * pitch + dx);
	}

	// Code stream: worst case 17 bytes per block
	byte *stream = (byte *)malloc(bw * bh * 17 + 16);
	byte *p = stream;
	for (int b = 0; b < bw * bh; b++) {
		const unsigned r = rnd() % 16;
		byte code;
		if (proc4 && r >= 13) {
			// run of n + 1 blocks from the previous frame, within the frame
			const int left = bw * bh - b;
			int n = (int)(rnd() % (r == 15 ? 256 : 8));
			if (n + 1 > left)
				n = left - 1;
			*p++ = 0x00;
			*p++ = (byte)n;
			b += n;
			continue;
		}
		if (r < 2)
			code = 0xFF;
		else if (r < 4)
			code = 0xFE;
		else if (r < 6)
			code = 0xFD;
		else
			code = (byte)(rnd() % 255);
		if (proc4 && code == 0x00)
			code = 1;	// 0x00 is the run code in proc4
		*p++ = code;
		int lit = 0;
		if (code == 0xFF)
			lit = 16;
		else if (fdfe && code == 0xFE)
			lit = 4;	// proc3: 2x2 blocks, proc4: 4x1 rows, 4 bytes both
		else if (fdfe && code == 0xFD)
			lit = 1;
		for (int k = 0; k < lit; k++)
			*p++ = (byte)rnd();
	}

	if (proc4) {
		if (fdfe)
			proc4WithFDFE(refCur, stream, nextOffs, bw, bh, pitch);
		else
			proc4WithoutFDFE(refCur, stream, nextOffs, bw, bh, pitch);
	} else {
		if (fdfe)
			proc3WithFDFE(refCur, stream, nextOffs, bw, bh, pitch);
		else
			proc3WithoutFDFE(refCur, stream, nextOffs, bw, bh, pitch);
	}
	smushCodec37Proc_020(asmCur, stream, nextOffs, bw, bh, pitch, _offsetTable, (fdfe ? 1 : 0) | (proc4 ? 2 : 0));

	const int bad = memcmp(refBuf, asmBuf, total) != 0;
	printf("%s %3dx%3d pitch %3d %-12s motion %2d: %s\n", proc4 ? "proc4" : "proc3", width, height, pitch,
		   fdfe ? "with FDFE" : "without FDFE", maxMotion, bad ? "MISMATCH" : "ok");
	free(stream);
	free(refBuf);
	free(asmBuf);
	return bad;
}

int main() {
	_offsetTable = (int16 *)malloc(255 * sizeof(int16));
	int bad = 0;
	for (int pass = 0; pass < 4; pass++) {
		bad += run(320, 200, false, 16);
		bad += run(320, 200, true, 16);
		bad += run(384, 242, true, 30);
		bad += run(384, 242, false, 30);
		bad += run(98, 37, true, 5);	// width not a multiple of 4
		bad += run(4, 4, true, 2);
		bad += run(640, 480, true, 40);
		bad += run(320, 200, false, 16, true);
		bad += run(320, 200, true, 16, true);
		bad += run(384, 242, false, 30, true);
		bad += run(98, 37, true, 5, true);
		bad += run(4, 4, false, 2, true);
		bad += run(640, 480, true, 40, true);
	}
	printf(bad ? "FAIL\n" : "ALL OK\n");
	return bad;
}
