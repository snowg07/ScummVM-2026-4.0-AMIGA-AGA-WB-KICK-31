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
 * loop registers:
 *   a0 src, a4 palette, a5 visible[], a6 Column
 *   d2 rle mask, d3 shr, d4 color, d5 rows left in the run,
 *   d6 row in the column, d7 height
 *   d0/d1/a1-a3 scratch; while a run is drawn d2/d3 hold the pitch and
 *   numStrips, d4 the color byte (the color index waits in a3)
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
#define C_MASKBIT	44
#define C_PITCH		48
#define C_NUMSTRIPS	52
#define C_SHR		56
#define C_RLEMASK	57
#define C_MODE1		58
#define C_FILTER	59

	.text
	.even
	.globl	_amigaCostumeColumn_020

_amigaCostumeColumn_020:
	movem.l	d2-d7/a2-a6,-(sp)
	move.l	48(sp),a6		| Column *: past the movem (44) and return address
	move.l	C_SRC(a6),a0
	move.l	C_PALETTE(a6),a4
	move.l	C_VISIBLE(a6),a5
	move.l	C_HEIGHT(a6),d7
	moveq	#0,d6
	move.l	C_LEN(a6),d5
	move.l	C_COLOR(a6),d4
	moveq	#0,d2
	move.b	C_RLEMASK(a6),d2
	moveq	#0,d3
	move.b	C_SHR(a6),d3
	tst.l	d5
	jne	.Lrun			| a run carried over from the previous column

/* next run: len = byte & mask (0: the next byte), color = byte >> shr */
.Lread:
	moveq	#0,d4
	move.b	(a0)+,d4
	move.l	d4,d5
	and.l	d2,d5
	lsr.l	d3,d4
	tst.l	d5
	jne	.Lgotlen
	move.b	(a0)+,d5		| d5 is 0, so this is the whole length
	jeq	.Lread			| malformed, skip as the C version does
.Lgotlen:
	tst.l	d4
	jeq	.Lrun
	tst.b	C_FILTER(a6)		| no shadows on a repeated column
	jeq	.Lrun
	cmp.w	#13,(a4,d4.l*2)
	jne	.Lrun
	moveq	#0,d4

/* batch = min(rows left in the column, rows left in the run) */
.Lrun:
	move.l	d7,d1
	sub.l	d6,d1
	cmp.l	d5,d1
	jle	.Lbatch
	move.l	d5,d1
.Lbatch:
	sub.l	d1,d5
	tst.l	d4
	jne	.Ldraw
	add.l	d1,d6			| transparent: only the row moves
	cmp.l	d7,d6
	jne	.Lread
	jra	.Ldone

/* opaque or shadow: n = visible[row + batch] - visible[row] rows */
.Ldraw:
	move.l	d6,d0			| first row
	add.l	d1,d6
	move.w	(a5,d6.l*2),d1
	sub.w	(a5,d0.l*2),d1
	jeq	.Lnext
	subq.w	#1,d1			| dbra count
	move.l	C_OFFDST(a6),a1
	move.l	(a1,d0.l*4),a1
	add.l	C_COLDST(a6),a1		| dst
	move.l	C_OFFMASK(a6),a2
	move.l	(a2,d0.l*4),a2
	add.l	C_COLMASK(a6),a2	| z-buffer
	move.l	C_PITCH(a6),d2
	move.l	C_NUMSTRIPS(a6),d3
	move.l	C_MASKBIT(a6),d0
	move.l	d4,a3			| keep the color index
	move.w	(a4,d4.l*2),d4		| palette entry
	cmp.w	#13,d4
	jne	.Lfill
	tst.b	C_MODE1(a6)
	jne	.Lshadow

.Lfill:
	btst	d0,(a2)
	jne	.Lfill_skip
	move.b	d4,(a1)
.Lfill_skip:
	add.l	d2,a1
	add.l	d3,a2
	dbra	d1,.Lfill
	jra	.Ldrawn

.Lshadow:
	move.l	C_SHADOW(a6),a4		| palette reloaded below
	moveq	#0,d4
.Lshadow_loop:
	btst	d0,(a2)
	jne	.Lshadow_skip
	move.b	(a1),d4
	move.b	(a4,d4.l),(a1)
.Lshadow_skip:
	add.l	d2,a1
	add.l	d3,a2
	dbra	d1,.Lshadow_loop
	move.l	C_PALETTE(a6),a4

.Ldrawn:
	move.l	a3,d4
	moveq	#0,d2
	move.b	C_RLEMASK(a6),d2
	moveq	#0,d3
	move.b	C_SHR(a6),d3
.Lnext:
	cmp.l	d7,d6
	jne	.Lread

/* column done: d5 rows of the run (color d4) go on in the next column */
.Ldone:
	move.l	a0,C_SRC(a6)
	move.l	d5,C_LEN(a6)
	move.l	d4,C_COLOR(a6)
	movem.l	(sp)+,d2-d7/a2-a6
	rts
