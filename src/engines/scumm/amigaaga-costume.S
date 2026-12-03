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
 * AmigaOS 3 AGA port: one column of a scaled costume limb, 68020.
 * Same as decodeColumn() in amigaaga-costume-scaled.h, which describes the
 * method and the Column struct.
 *
 * extern "C" void amigaCostumeColumn_020(Column *c);
 *
 * One copy of the loop per run byte layout (shr 3, 4 or 2), so the length
 * mask and the shift are constants and everything else stays in registers:
 *   a0 src, a1 destination, a2 z-buffer, a4 palette, a5 visible[] at the
 *   column end, a6 Column
 *   d0 z-buffer bit (bits 0-2, btst on memory only uses those), bit 30
 *      shadow mode, bit 31 shadow filter (repeated column)
 *   d2 pitch, d3 numStrips, d4 color, d5 rows left in the run,
 *   d6 row - height (counts up to 0)
 *   d1/d7/a3 scratch, d7 holds the color byte while a run is drawn
 * a1/a2 always point at the destination row of the current row: a drawn run
 * leaves them there, a transparent run reloads them from the offset tables.
 */

/* struct Column */
#define C_SRC		0
#define C_COLDST	4
#define C_COLMASK	8
#define C_OFFDST	12
#define C_OFFMASK	16
#define C_VISIBLE	20
#define C_PALETTE	24
#define C_SHADOW	28
#define C_HEIGHT	32
#define C_LEN		36
#define C_COLOR		40
#define C_FLAGS		44
#define C_PITCH		48
#define C_NUMSTRIPS	52
#define C_SHR		56

/* d1 = rows of this run in the column, d5 -= d1, d6 += d1, a3 = first row,
   then d1 = destination rows the run covers */
.macro BATCH
	move.l	d6,d1
	neg.l	d1
	cmp.l	d5,d1
	jle	1f
	move.l	d5,d1
1:	sub.l	d1,d5
	move.l	d6,a3
	add.l	d1,d6
	move.w	(a5,d6.l*2),d1
	sub.w	(a5,a3.l*2),d1
.endm

.macro COLUMN sh, mask
.Lstart_\sh:
	tst.l	d5
	jeq	.Lread_\sh
	/* a run carried over from the previous column, already filtered */
	tst.l	d4
	jeq	.Lclear_\sh
	move.w	(a4,d4.l*2),d7
	cmp.w	#13,d7
	jne	.Lopaque_\sh
	btst	#30,d0
	jne	.Lshadow_\sh
	jra	.Lopaque_\sh

/* next run: len = byte & mask (0: the next byte), color = byte >> shr */
.Lread_\sh:
	moveq	#0,d4
	move.b	(a0)+,d4
	moveq	#\mask,d5
	and.b	d4,d5
	jeq	.Lext_\sh
	lsr.b	#\sh,d4
	jeq	.Lclear_\sh
.Lcolor_\sh:
	move.w	(a4,d4.l*2),d7
	cmp.w	#13,d7
	jeq	.L13_\sh
.Lopaque_\sh:
	BATCH
	jeq	.Lnext_\sh
	subq.w	#1,d1
.Lfill_\sh:
	btst	d0,(a2)
	jne	2f
	move.b	d7,(a1)
2:	add.l	d2,a1
	add.l	d3,a2
	dbra	d1,.Lfill_\sh
.Lnext_\sh:
	tst.l	d6			| not at the column end: the run is used up
	jne	.Lread_\sh
	jra	.Ldone

.Lext_\sh:
	move.b	(a0)+,d5		| d5 is 0, so this is the whole length
	jeq	.Lread_\sh		| malformed, skip as the C version does
	lsr.b	#\sh,d4
	jne	.Lcolor_\sh

/* transparent: only the row moves, and the pointers if the row is visible */
.Lclear_\sh:
	BATCH
	jeq	.Lnext_\sh
	move.l	C_OFFDST(a6),a1
	move.l	(a1,d6.l*4),a1
	add.l	C_COLDST(a6),a1
	move.l	C_OFFMASK(a6),a2
	move.l	(a2,d6.l*4),a2
	add.l	C_COLMASK(a6),a2
	jra	.Lnext_\sh

/* palette entry 13: nothing on a repeated column, the shadow table in
   shadow mode, otherwise a plain color */
.L13_\sh:
	tst.l	d0
	jpl	3f
	moveq	#0,d4
	jra	.Lclear_\sh
3:	btst	#30,d0
	jeq	.Lopaque_\sh
.Lshadow_\sh:
	BATCH
	jeq	.Lnext_\sh
	subq.w	#1,d1
	move.l	C_SHADOW(a6),a3
	moveq	#0,d7
4:	btst	d0,(a2)
	jne	5f
	move.b	(a1),d7
	move.b	(a3,d7.l),(a1)
5:	add.l	d2,a1
	add.l	d3,a2
	dbra	d1,4b
	jra	.Lnext_\sh
.endm

	.text
	.even
	.globl	_amigaCostumeColumn_020

_amigaCostumeColumn_020:
	movem.l	d2-d7/a2-a6,-(sp)
	move.l	48(sp),a6		| Column *: past the movem (44) and return address
	move.l	C_SRC(a6),a0
	move.l	C_COLDST(a6),a1
	move.l	C_COLMASK(a6),a2
	move.l	C_PALETTE(a6),a4
	move.l	C_VISIBLE(a6),a5
	move.l	C_FLAGS(a6),d0
	move.l	C_PITCH(a6),d2
	move.l	C_NUMSTRIPS(a6),d3
	move.l	C_LEN(a6),d5
	move.l	C_COLOR(a6),d4
	move.l	C_HEIGHT(a6),d6
	neg.l	d6
	move.b	C_SHR(a6),d1
	cmp.b	#3,d1
	jeq	.Lstart_3
	cmp.b	#4,d1
	jeq	.Lstart_4
	jra	.Lstart_2

	COLUMN	3, 7
	COLUMN	4, 15
	COLUMN	2, 3

/* column done: d5 rows of the run (color d4) go on in the next column */
.Ldone:
	move.l	a0,C_SRC(a6)
	move.l	d5,C_LEN(a6)
	move.l	d4,C_COLOR(a6)
	movem.l	(sp)+,d2-d7/a2-a6
	rts
