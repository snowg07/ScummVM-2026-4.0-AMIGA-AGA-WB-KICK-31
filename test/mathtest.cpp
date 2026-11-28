// soft-float ops and a few libm calls (libnix sends them all to the
// mathieee libraries), every step logged to PROGDIR:mathtest.log
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
int main(int argc, char **argv) {
	FILE *f = fopen("PROGDIR:mathtest.log", "w");
	volatile double a = argc + 0.5, b = 3.25;
	volatile float fa = argc + 0.25f, fb = 1.5f;
	fprintf(f, "start\n"); fflush(f);
	double s = a + b; fprintf(f, "add %d\n", (int)(s * 100)); fflush(f);
	double m = a * b; fprintf(f, "mul %d\n", (int)(m * 100)); fflush(f);
	double d = a / b; fprintf(f, "div %d\n", (int)(d * 1000)); fflush(f);
	float fs = fa * fb + fa / fb; fprintf(f, "float %d\n", (int)(fs * 1000)); fflush(f);
	double t = atan2(a, b); fprintf(f, "atan2 %d\n", (int)(t * 1000)); fflush(f);
	float ac = acosf(0.5f); fprintf(f, "acosf %d\n", (int)(ac * 1000)); fflush(f);
	double p = pow(a, b); fprintf(f, "pow %d\n", (int)p); fflush(f);
	fprintf(f, "done\n"); fclose(f);
	return 0;
}
