// Host test of amigaaga-string.cpp against libc (random sizes/offsets/overlaps).
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
namespace X {
#define memcpy x_memcpy
#define memmove x_memmove
#define memset x_memset
#define __amigaos3__ 1
#include "IMPL"
}
int main() {
	static unsigned char a[4096], b[4096], ref[4096];
	srand(7); int bad = 0;
	for (int it = 0; it < 200000; it++) {
		for (int i = 0; i < 4096; i++) a[i] = b[i] = ref[i] = rand();
		int n = rand() % 600, so = rand() % 1500, dof = rand() % 1500, op = rand() % 3;
		if (op == 0) { x_memcpy(b + dof, a + so, n); memcpy(ref + dof, a + so, n); }
		else if (op == 1) { int s2 = dof + (rand() % 64) - 32; if (s2 < 0) s2 = 0; x_memmove(b + dof, b + s2, n); memmove(ref + dof, ref + s2, n); }
		else { int c = rand() & 255; x_memset(b + dof, c, n); memset(ref + dof, c, n); }
		if (memcmp(b, ref, 4096)) { if (bad++ < 5) printf("mismatch op %d n %d so %d dof %d\n", op, n, so, dof); }
	}
	printf(bad ? "FAIL %d\n" : "OK: memcpy/memmove/memset match libc (200000 random cases)\n", bad);
	return bad != 0;
}
