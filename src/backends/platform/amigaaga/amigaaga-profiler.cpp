/* ScummVM - Graphic Adventure Engine
 *
 * ScummVM is the legal property of its developers, whose names
 * are too numerous to list here. Please refer to the COPYRIGHT
 * file distributed with this source distribution.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 *
 */


#define FORBIDDEN_SYMBOL_ALLOW_ALL

#include "backends/platform/amigaaga/amigaaga-profiler.h"

#include <stdio.h>

#include <exec/interrupts.h>
#include <exec/memory.h>
#include <hardware/intbits.h>
#include <proto/exec.h>

int main(int argc, char *argv[]);

namespace {

const uint32 kMaxSamples = 16384;
const char *const kProfileFile = "PROGDIR:profile.bin";

uint32 *s_samples = nullptr;
volatile uint32 s_count = 0;
uint32 s_flushed = 0;
struct Interrupt s_interrupt;
bool s_running = false;

} // End of anonymous namespace

/*
 * Called by the server stub with the supervisor stack pointer. The CPU
 * exception frame of the level 3 interrupt (format 0, vector offset 0x6C:
 * SR, PC, format/vector word) sits a little above it, after the registers
 * saved by the system interrupt dispatcher; it is found by scanning for the
 * format word and checking that the saved SR is a user mode SR.
 */
extern "C" void amigaProfSample(const uint16 *sp) {
	if (!s_samples || s_count >= kMaxSamples)
		return;

	for (int i = 3; i < 160; ++i) {
		if (sp[i] != 0x006C)
			continue;
		const uint16 sr = sp[i - 3];
		if (sr & 0xFF00)
			continue;	// user mode code runs with S/T clear and mask 0
		const uint32 pc = ((uint32)sp[i - 2] << 16) | sp[i - 1];
		if ((pc & 1) || pc < 0x400)
			continue;	// not a program counter: false match
		s_samples[s_count++] = pc;
		return;
	}
}

// Exec interrupt server: must return with D0 = 0 and the Z flag set
asm(
	"	.text\n"
	"	.even\n"
	"	.globl	_amigaProfServer\n"
	"_amigaProfServer:\n"
	"	move.l	sp,-(sp)\n"
	"	jsr	_amigaProfSample\n"
	"	addq.l	#4,sp\n"
	"	moveq	#0,d0\n"
	"	rts\n"
);
extern "C" void amigaProfServer();

namespace AmigaAGA {

void profilerStart() {
	if (s_running)
		return;

	s_samples = (uint32 *)AllocVec(kMaxSamples * sizeof(uint32), MEMF_PUBLIC | MEMF_CLEAR);
	if (!s_samples)
		return;
	s_count = 0;
	s_flushed = 0;

	FILE *f = fopen(kProfileFile, "wb");
	if (f) {
		const uint32 header[2] = { 0x50524F46 /* PROF */, (uint32)(void *)&main };
		fwrite(header, sizeof(header), 1, f);
		fclose(f);
	}

	s_interrupt.is_Node.ln_Type = NT_INTERRUPT;
	s_interrupt.is_Node.ln_Pri = -60;
	s_interrupt.is_Node.ln_Name = (char *)"ScummVM profiler";
	s_interrupt.is_Data = nullptr;
	s_interrupt.is_Code = (void (*)())amigaProfServer;
	AddIntServer(INTB_VERTB, &s_interrupt);
	s_running = true;
}

void profilerFlush() {
	if (!s_running)
		return;

	const uint32 count = s_count;
	if (count == s_flushed)
		return;

	FILE *f = fopen(kProfileFile, "ab");
	if (f) {
		fwrite(s_samples + s_flushed, sizeof(uint32), count - s_flushed, f);
		fclose(f);
	}
	s_flushed = count;
}

uint32 profilerSampleCount() {
	return s_count;
}

void profilerStop() {
	if (!s_running)
		return;

	RemIntServer(INTB_VERTB, &s_interrupt);
	s_running = false;
	profilerFlush();
	FreeVec(s_samples);
	s_samples = nullptr;
}

} // End of namespace AmigaAGA
