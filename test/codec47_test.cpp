// 68020 test (run under vamos or on an Amiga): the Amiga version of the
// codec47 decoder (engines/scumm/smush/codec47.cpp compiled with AMIGAAGA:
// long fills, native order glyph tables) must decode the frames of real
// SMUSH movies exactly like the original code.
//
// codec47.cpp is compiled twice into two namespaces (see run_codec47_test.sh):
//   C47Ref: original code (AMIGAAGA undefined)
//   C47New: Amiga code (AMIGAAGA defined)
// Every codec 47 FOBJ of the given .san files is decoded with both decoders
// and the frames are compared byte for byte.
#define FORBIDDEN_SYMBOL_ALLOW_ALL
#include "common/scummsys.h"

#define Scumm C47Ref
#include "scumm/smush/codec47.h"
#undef Scumm
#undef SCUMM_SMUSH_CODEC_47_H

#define AMIGAAGA
#define Scumm C47New
#include "scumm/smush/codec47.h"
#undef Scumm

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

void error(const char *s, ...) {
	va_list va;
	va_start(va, s);
	vprintf(s, va);
	va_end(va);
	printf("\n");
	exit(2);
}

// Same as engines/scumm/bomp.cpp (codec 47 sub-codec 5)
static void bompLine(byte *dst, const byte *src, int len, bool setZero) {
	while (len > 0) {
		byte code = *src++;
		int num = (code >> 1) + 1;
		if (num > len)
			num = len;
		len -= num;
		if (code & 1) {
			byte color = *src++;
			if (setZero || color)
				memset(dst, color, num);
			dst += num;
		} else {
			while (num--) {
				byte color = *src++;
				if (setZero || color)
					*dst = color;
				dst++;
			}
		}
	}
}
namespace C47Ref { void bompDecodeLine(byte *dst, const byte *src, int len, bool setZero) { bompLine(dst, src, len, setZero); } }
namespace C47New { void bompDecodeLine(byte *dst, const byte *src, int len, bool setZero) { bompLine(dst, src, len, setZero); } }

static uint32 be32(const byte *p) { return ((uint32)p[0] << 24) | ((uint32)p[1] << 16) | ((uint32)p[2] << 8) | p[3]; }
static uint16 le16(const byte *p) { return (uint16)(p[0] | (p[1] << 8)); }

static int frames = 0, bad = 0;

static void decodeFobj(const byte *p, uint32 size, C47Ref::SmushDeltaGlyphsDecoder *&ref, C47New::SmushDeltaGlyphsDecoder *&neu,
					   byte *&refOut, byte *&newOut, int &w, int &h) {
	if (size < 14 || le16(p) != 47)
		return;
	const int width = le16(p + 6), height = le16(p + 8);
	if (!ref) {
		w = width;
		h = height;
		ref = new C47Ref::SmushDeltaGlyphsDecoder(w, h);
		neu = new C47New::SmushDeltaGlyphsDecoder(w, h);
		refOut = (byte *)calloc(w * h, 1);
		newOut = (byte *)calloc(w * h, 1);
	}
	const bool r1 = ref->decode(refOut, p + 14);
	const bool r2 = neu->decode(newOut, p + 14);
	frames++;
	if (r1 != r2 || memcmp(refOut, newOut, w * h) != 0) {
		if (bad < 5)
			printf("  frame %d differs\n", frames);
		bad++;
	}
}

static int runFile(const char *name) {
	FILE *f = fopen(name, "rb");
	if (!f) {
		printf("%s: cannot open\n", name);
		return 1;
	}

	C47Ref::SmushDeltaGlyphsDecoder *ref = nullptr;
	C47New::SmushDeltaGlyphsDecoder *neu = nullptr;
	byte *refOut = nullptr, *newOut = nullptr, *chunk = nullptr;
	uint32 chunkCap = 0;
	int w = 0, h = 0;
	const int frames0 = frames, bad0 = bad;

	// ANIM { AHDR, FRME { FOBJ, IACT, ... }, ... }; sizes big endian, chunks
	// padded to even. Read one top level chunk at a time (vamos has little RAM).
	byte hdr[8];
	fseek(f, 8, SEEK_SET);
	while (fread(hdr, 1, 8, f) == 8) {
		const uint32 tag = be32(hdr), size = be32(hdr + 4);
		const uint32 padded = size + (size & 1);
		if (tag != 0x46524D45) {	// not 'FRME'
			fseek(f, padded, SEEK_CUR);
			continue;
		}
		if (padded > chunkCap) {
			free(chunk);
			chunkCap = padded;
			chunk = (byte *)malloc(chunkCap);
		}
		if (fread(chunk, 1, padded, f) < size)
			break;
		uint32 sub = 0;
		while (sub + 8 <= size) {
			const uint32 stag = be32(chunk + sub), ssize = be32(chunk + sub + 4);
			if (stag == 0x464F424A)	// 'FOBJ'
				decodeFobj(chunk + sub + 8, ssize, ref, neu, refOut, newOut, w, h);
			sub += 8 + ssize + (ssize & 1);
		}
	}
	fclose(f);
	printf("%s: %dx%d, %d codec47 frames, %d different\n", name, w, h, frames - frames0, bad - bad0);
	delete ref;
	delete neu;
	free(refOut);
	free(newOut);
	free(chunk);
	return 0;
}

// Synthetic codec 47 streams (sub-codec 2) with every block type except the
// motion copies, whose code the Amiga version does not change and which
// could read outside the buffers with random vectors: fills (0xFE, 0xF8-0xFB),
// glyphs (0xFD), copies from the previous buffer (0xFC) and sub-blocks (0xFF).
static unsigned seed = 1234567;
static unsigned rnd() { seed = seed * 1103515245u + 12345u; return seed >> 8; }

static void genLevel(byte *&p, int level) {
	const unsigned r = rnd() % (level == 3 ? 4 : 5);
	switch (r) {
	case 0:	*p++ = 0xFE; *p++ = (byte)rnd(); break;
	case 1:	*p++ = (byte)(0xF8 + rnd() % 4); break;
	case 2:	*p++ = 0xFC; break;
	case 3:
		*p++ = 0xFF;
		if (level == 3) {
			for (int i = 0; i < 4; i++)
				*p++ = (byte)rnd();
		} else {
			for (int i = 0; i < 4; i++)
				genLevel(p, level + 1);
		}
		break;
	default:	*p++ = 0xFD; *p++ = (byte)rnd(); *p++ = (byte)rnd(); *p++ = (byte)rnd(); break;
	}
}

static void runSynthetic(int w, int h, int nFrames) {
	C47Ref::SmushDeltaGlyphsDecoder ref(w, h);
	C47New::SmushDeltaGlyphsDecoder neu(w, h);
	byte *refOut = (byte *)calloc(w * h, 1), *newOut = (byte *)calloc(w * h, 1);
	const int blocks = ((w + 7) / 8) * ((h + 7) / 8);
	byte *frame = (byte *)malloc(26 + blocks * 120 + 64);
	const int frames0 = frames, bad0 = bad;
	for (int n = 0; n < nFrames; n++) {
		memset(frame, 0, 26);
		frame[0] = (byte)n;			// seqNb (LE)
		frame[1] = (byte)(n >> 8);
		frame[2] = 2;				// sub-codec 2: decode2()
		frame[3] = (byte)(rnd() % 3);	// buffer rotation
		for (int i = 8; i < 14; i++)	// fill colours 0xF8-0xFB, initial buffers
			frame[i] = (byte)rnd();
		byte *p = frame + 26;
		for (int b = 0; b < blocks; b++)
			genLevel(p, 1);
		const bool r1 = ref.decode(refOut, frame);
		const bool r2 = neu.decode(newOut, frame);
		frames++;
		if (r1 != r2 || memcmp(refOut, newOut, w * h) != 0) {
			if (bad - bad0 < 5)
				printf("  synthetic %dx%d frame %d differs\n", w, h, n);
			bad++;
		}
	}
	printf("synthetic %dx%d: %d frames, %d different\n", w, h, frames - frames0, bad - bad0);
	free(frame);
	free(refOut);
	free(newOut);
}

int main(int argc, char **argv) {
	runSynthetic(320, 200, 40);
	runSynthetic(640, 480, 10);
	for (int i = 1; i < argc; i++)
		runFile(argv[i]);
	printf(frames && !bad ? "ALL OK (%d frames)\n" : "FAIL (%d frames)\n", frames);
	return frames && !bad ? 0 : 1;
}
