// single precision primitives one at a time with mathFixInstall() active,
// log flushed before and after each so a crash shows which one
#include <stdio.h>
#include <exec/execbase.h>
#include <proto/exec.h>
namespace AmigaAGA { void mathFixInstall(); void mathFixRemove(); }
extern struct ExecBase *SysBase;
extern "C" { float __addsf3(float, float); float __mulsf3(float, float); float __divsf3(float, float); float __subsf3(float, float); int __cmpsf2(float, float); }
static FILE *f;
#define STEP(name, expr) do { fprintf(f, "%s...", name); fflush(f); volatile float r = (expr); union { float x; unsigned u; } c; c.x = r; fprintf(f, " ok %08x\n", c.u); fflush(f); } while (0)
int main(int argc, char **argv) {
	f = fopen("PROGDIR:sftest.log", "w");
	fprintf(f, "AttnFlags %04x\n", SysBase->AttnFlags); fflush(f);
	AmigaAGA::mathFixInstall();
	volatile float a = 1.5f, b = 2.25f;
	STEP("add", __addsf3(a, b));
	STEP("sub", __subsf3(a, b));
	STEP("mul", __mulsf3(a, b));
	STEP("div", __divsf3(a, b));
	fprintf(f, "cmp..."); fflush(f); int c = __cmpsf2(a, b); fprintf(f, " ok %d\n", c);
	AmigaAGA::mathFixRemove();
	fprintf(f, "done\n"); fclose(f);
	return 0;
}
