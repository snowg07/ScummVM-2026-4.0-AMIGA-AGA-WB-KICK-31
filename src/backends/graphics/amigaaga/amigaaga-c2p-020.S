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

/*
 * 68020 c2p, 8 planes at plane0 + n * delta (Intuition screen bitmaps,
 * interleaved or not).
 *
 * Same merge network as amigaaga-c2p.cpp. Per 32 pixels, passes 1 (shift 16,
 * swap/eor.w x3/swap, no temp) and 4 (shift 2) on pairs (x, x+4) split the
 * longs into two groups of 4. Passes 2, 3, 5 then run per group in one shared
 * subroutine, keeps the loop small for the 020's 256 byte icache.
 *
 * A (rows 0..3) -> planes 7,3,6,2, B (rows 4..7) -> planes 5,1,4,0. A is just
 * B moved up by 2*delta, so one store sequence does both:
 *   d0 -> base+5d, d1 -> base+d, d2 -> base+4d, d3 -> base
 *
 * extern "C" void amigaC2P020(const byte *src, byte *plane0, uint32 delta,
 *                             int groupsPerRow, int rows,
 *                             int srcModulo, int dstModulo);
 *
 * no Forbid()/Permit(), sp never used as scratch
 */

	.text
	.even
	.globl	_amigaC2P020

/* args: past 16 bytes scratch (group B), 44 movem, 4 ret */
SRC		= 16+48
DST		= 16+52
DELTA	= 16+56
GROUPS	= 16+60
ROWS	= 16+64
SRCMOD	= 16+68
DSTMOD	= 16+72

_amigaC2P020:
	movem.l	d2-d7/a2-a6,-(sp)
	lea	-16(sp),sp
	move.l	SRC(sp),a0
	move.l	DST(sp),a1
	move.l	DELTA(sp),d0
	move.l	d0,a2			/* a2 = d */
	move.l	d0,d1
	lsl.l	#2,d1
	add.l	d0,d1
	move.l	d1,a4			/* a4 = 5d */
	add.l	d0,d0
	move.l	d0,a3			/* a3 = 2d */
	tst.l	ROWS(sp)
	ble	.done
	tst.l	GROUPS(sp)
	ble	.done

.row:
	move.l	GROUPS(sp),d7
	subq.l	#1,d7

.group:
	movem.l	(a0)+,d0-d3		/* rows 0..3 (group A) */

	/* pair (0,4): pass 1 by swap, then pass 4 */
	move.l	(a0)+,d5
	swap	d5
	eor.w	d0,d5
	eor.w	d5,d0
	eor.w	d0,d5
	swap	d5
	move.l	d5,d4
	lsr.l	#2,d4
	eor.l	d0,d4
	and.l	#0x33333333,d4
	eor.l	d4,d0
	lsl.l	#2,d4
	eor.l	d4,d5
	move.l	d5,(sp)

	/* pair (1,5) */
	move.l	(a0)+,d5
	swap	d5
	eor.w	d1,d5
	eor.w	d5,d1
	eor.w	d1,d5
	swap	d5
	move.l	d5,d4
	lsr.l	#2,d4
	eor.l	d1,d4
	and.l	#0x33333333,d4
	eor.l	d4,d1
	lsl.l	#2,d4
	eor.l	d4,d5
	move.l	d5,4(sp)

	/* pair (2,6) */
	move.l	(a0)+,d5
	swap	d5
	eor.w	d2,d5
	eor.w	d5,d2
	eor.w	d2,d5
	swap	d5
	move.l	d5,d4
	lsr.l	#2,d4
	eor.l	d2,d4
	and.l	#0x33333333,d4
	eor.l	d4,d2
	lsl.l	#2,d4
	eor.l	d4,d5
	move.l	d5,8(sp)

	/* pair (3,7) */
	move.l	(a0)+,d5
	swap	d5
	eor.w	d3,d5
	eor.w	d5,d3
	eor.w	d3,d5
	swap	d5
	move.l	d5,d4
	lsr.l	#2,d4
	eor.l	d3,d4
	and.l	#0x33333333,d4
	eor.l	d4,d3
	lsl.l	#2,d4
	eor.l	d4,d5
	move.l	d5,12(sp)

	lea	(a1,a3.l),a6		/* group A: base + 2d */
	bsr.s	.groupPasses
	movem.l	(sp),d0-d3		/* group B */
	move.l	a1,a6
	bsr.s	.groupPasses

	addq.l	#4,a1
	dbra	d7,.group

	add.l	SRCMOD(sp),a0
	add.l	DSTMOD(sp),a1
	subq.l	#1,ROWS(sp)
	bgt	.row

.done:
	lea	16(sp),sp
	movem.l	(sp)+,d2-d7/a2-a6
	rts

/* passes 2, 3, 5 on d0-d3, d4 temp, stores at a6 + 5d/d/4d/0.
   scratch is at 4(sp) in here, ret addr on top */
.groupPasses:
	move.l	d2,d4			/* pass 2: (2,0) (3,1), shift 8 */
	lsr.l	#8,d4
	eor.l	d0,d4
	and.l	#0x00ff00ff,d4
	eor.l	d4,d0
	lsl.l	#8,d4
	eor.l	d4,d2
	move.l	d3,d4
	lsr.l	#8,d4
	eor.l	d1,d4
	and.l	#0x00ff00ff,d4
	eor.l	d4,d1
	lsl.l	#8,d4
	eor.l	d4,d3

	move.l	d1,d4			/* pass 3: (1,0) (3,2), shift 4 */
	lsr.l	#4,d4
	eor.l	d0,d4
	and.l	#0x0f0f0f0f,d4
	eor.l	d4,d0
	lsl.l	#4,d4
	eor.l	d4,d1
	move.l	d3,d4
	lsr.l	#4,d4
	eor.l	d2,d4
	and.l	#0x0f0f0f0f,d4
	eor.l	d4,d2
	lsl.l	#4,d4
	eor.l	d4,d3

	move.l	d2,d4			/* pass 5: (2,0) (3,1), shift 1 */
	lsr.l	#1,d4
	eor.l	d0,d4
	and.l	#0x55555555,d4
	eor.l	d4,d0
	add.l	d4,d4
	eor.l	d4,d2
	move.l	d3,d4
	lsr.l	#1,d4
	eor.l	d1,d4
	and.l	#0x55555555,d4
	eor.l	d4,d1
	add.l	d4,d4
	eor.l	d4,d3

	move.l	d0,(a6,a4.l)		/* 5d */
	move.l	d1,(a6,a2.l)		/* d */
	move.l	d2,(a6,a2.l*4)		/* 4d */
	move.l	d3,(a6)			/* 0 */
	rts
