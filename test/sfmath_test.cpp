// host test: amigaSoftSPMul/Div bit for bit vs the host FPU (any NaN counts as NaN)
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cmath>
#include <random>
extern "C" unsigned long amigaSoftSPMul(unsigned long, unsigned long);
extern "C" unsigned long amigaSoftSPDiv(unsigned long, unsigned long);
static uint32_t bits(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }
static float fl(uint32_t u) { float f; memcpy(&f, &u, 4); return f; }
int main() {
	std::mt19937 rng(42);
	long bad = 0, n = 0;
	auto check = [&](uint32_t a, uint32_t b) {
		float fa = fl(a), fb = fl(b);
		uint32_t rm = bits(fa * fb), rd = bits(fa / fb);
		uint32_t sm = (uint32_t)amigaSoftSPMul(a, b), sd = (uint32_t)amigaSoftSPDiv(a, b);
		bool okm = std::isnan(fl(rm)) ? std::isnan(fl(sm)) : rm == sm;
		bool okd = std::isnan(fl(rd)) ? std::isnan(fl(sd)) : rd == sd;
		if (!okm || !okd) { if (bad < 8) printf("mismatch a=%08x b=%08x mul %08x/%08x div %08x/%08x\n", a, b, rm, sm, rd, sd); bad++; }
		n++;
	};
	const uint32_t specials[] = {0, 0x80000000u, 1, 0x80000001u, 0x007fffffu, 0x00800000u, 0x3f800000u, 0xbf800000u,
		0x7f7fffffu, 0xff7fffffu, 0x7f800000u, 0xff800000u, 0x7fc00000u, 0x40490fdbu, 0x00000002u, 0x00400000u, 0x33800000u, 0x4b800000u};
	for (uint32_t a : specials) for (uint32_t b : specials) check(a, b);
	for (int i = 0; i < 4000000; i++) check(rng(), rng());
	// typical exponents, then tiny/denormal ones against moderate ones (underflow)
	for (int i = 0; i < 2000000; i++) {
		uint32_t a = (rng() & 0x807fffffu) | ((uint32_t)(100 + rng() % 56) << 23);
		uint32_t b = (rng() & 0x807fffffu) | ((uint32_t)(100 + rng() % 56) << 23);
		check(a, b);
		uint32_t c = (rng() & 0x807fffffu) | ((uint32_t)(rng() % 30) << 23);
		uint32_t d = (rng() & 0x807fffffu) | ((uint32_t)(110 + rng() % 30) << 23);
		check(c, d);
	}
	printf(bad ? "FAIL: %ld/%ld mismatches\n" : "OK: %ld cases bit-exact\n", bad ? bad : n, n);
	return bad != 0;
}
