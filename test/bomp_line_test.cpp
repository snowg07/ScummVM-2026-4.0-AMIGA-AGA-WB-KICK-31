/* AMIGAAGA bompApplyMask() and bompApplyShadow() (skip whole mask bytes of 0
 * and runs of 4 transparent pixels) against the original ones, on random
 * lines: mask bits, start bit, transparency colour, shadow modes 0, 1, 3,
 * HE7 check, unaligned source and destination.
 * usage: bomp_line_test [cases]   (built and run by run_bomp_line_test.sh)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

typedef uint8_t byte;
typedef uint32_t uint32;
typedef int32_t int32;
#define assert(x) do { if (!(x)) abort(); } while (0)
static void error(const char *, ...) { abort(); }
// what common/endian.h gives with AMIGAAGA on a 68020: one move each
typedef uint32 __attribute__((may_alias)) uint32_alias;
static inline uint32 READ_UINT32(const void *p) { return *(const uint32_alias *)p; }
static inline void WRITE_UINT32(void *p, uint32 v) { *(uint32_alias *)p = v; }

#define DECLARE_SHADOWS \
	void bompApplyShadow0(const byte *shadowPalette, const byte *line_buffer, byte *dst, int32 size, byte transparency, bool HE7Check); \
	void bompApplyShadow1(const byte *shadowPalette, const byte *line_buffer, byte *dst, int32 size, byte transparency); \
	void bompApplyShadow3(const byte *shadowPalette, const byte *line_buffer, byte *dst, int32 size, byte transparency);

namespace Ref {
DECLARE_SHADOWS
#include "bomp_ref.inc"
}
namespace New {
DECLARE_SHADOWS
#include "bomp_new.inc"
}

static uint32 seed = 1;
static int rnd(int n) {
	seed = seed * 1103515245u + 12345u;
	return (int)((seed >> 8) % (uint32)n);
}

int main(int argc, char **argv) {
	const long cases = argc > 1 ? atol(argv[1]) : 100000;
	static byte pal[256 * 8], line[1100], l1[1100], l2[1100], d1[1100], d2[1100], mask[200];
	for (int i = 0; i < 256 * 8; i++)
		pal[i] = rnd(256);
	for (long it = 0; it < cases; it++) {
		const int size = 1 + rnd(400), off = rnd(8), doff = rnd(8);
		const byte t = rnd(2) ? 255 : rnd(256);
		const int dens = rnd(4);
		for (int i = 0; i < 1100; i++) {
			const int r = rnd(8);
			line[i] = (dens == 0 || r < dens * 2) ? t : (r == 7 ? 13 : rnd(16));
			if (rnd(3) == 0)
				line[i] = rnd(256);
		}
		for (int i = 0; i < 200; i++)
			mask[i] = rnd(3) ? 0 : rnd(256);
		const byte maskbit = 128 >> rnd(8);
		memcpy(l1, line, sizeof(line));
		memcpy(l2, line, sizeof(line));
		Ref::bompApplyMask(l1 + off, mask, maskbit, size, t);
		New::bompApplyMask(l2 + off, mask, maskbit, size, t);
		if (memcmp(l1, l2, sizeof(l1))) {
			printf("bompApplyMask differs, case %ld\n", it);
			return 1;
		}
		for (int i = 0; i < 1100; i++)
			d1[i] = d2[i] = rnd(256);
		static const int modes[3] = { 0, 1, 3 };
		const int mode = modes[rnd(3)];
		const bool he7 = rnd(2);
		Ref::bompApplyShadow(mode, pal, l1 + off, d1 + doff, size, t, he7);
		New::bompApplyShadow(mode, pal, l2 + off, d2 + doff, size, t, he7);
		if (memcmp(d1, d2, sizeof(d1))) {
			printf("bompApplyShadow mode %d differs, case %ld\n", mode, it);
			return 1;
		}
	}
	printf("%ld cases, no difference\n", cases);
	return 0;
}
