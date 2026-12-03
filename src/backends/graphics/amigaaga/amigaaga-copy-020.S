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
 * AmigaOS 3 AGA port: copy of a game screen rect into the backend's copy,
 * tile by tile, 68020. See amigaaga-copy.h.
 *
 * extern "C" int amigaCopyRectTiles_020(byte *dst, const byte *src,
 *     int dstPitch, int srcPitch, int rows, const AmigaAGACopyChunk *chunks,
 *     int numChunks, byte *dirty, int tileRow, int tileH, int dirtyPitch);
 *
 * a0/a1 src/dst of the chunk, a2/a3 dst/src row starts, a4 chunks,
 * a5 dirty flags of the current tile row
 * d0 count, d1 chunk length, d2 tile column, d3 result, d4 chunks left,
 * d5 rows left, d6 row in the tile row
 * Misaligned longs are fine on the 020.
 */

/* args: past 36 movem, 4 ret */
DST		= 40
SRC		= 44
DPITCH	= 48
SPITCH	= 52
ROWS	= 56
CHUNKS	= 60
NUM		= 64
DIRTY	= 68
TILEROW	= 72
TILEH	= 76
DIRTYPITCH = 80

	.text
	.even
	.globl	_amigaCopyRectTiles_020

_amigaCopyRectTiles_020:
	movem.l	d2-d6/a2-a5,-(sp)
	move.l	DST(sp),a2
	move.l	SRC(sp),a3
	move.l	DIRTY(sp),a5
	move.l	TILEROW(sp),d6
	move.l	ROWS(sp),d5
	moveq	#0,d3
	tst.l	d5
	jle	.Lend

.Lrow:
	move.l	CHUNKS(sp),a4
	move.l	NUM(sp),d4
	subq.l	#1,d4
	jmi	.Lrowdone

.Lchunk:
	move.w	(a4)+,d0		| offset
	lea	(a3,d0.w),a0
	lea	(a2,d0.w),a1
	move.w	(a4)+,d1		| length
	move.w	(a4)+,d2		| column, -1 off screen
	jmi	.Lcopy
	tst.b	(a5,d2.w)
	jne	.Lcopy			| redrawn anyway

	/* compare the longs, then the bytes left */
	move.w	d1,d0
	lsr.w	#2,d0
	jeq	.Lcmpbytes
	subq.w	#1,d0
.Lcmpl:
	cmpm.l	(a0)+,(a1)+
	dbne	d0,.Lcmpl
	jne	.Ldiffl
.Lcmpbytes:
	move.w	d1,d0
	and.w	#3,d0
	jeq	.Lnext			| no difference
	subq.w	#1,d0
.Lcmpb:
	cmpm.b	(a0)+,(a1)+
	dbne	d0,.Lcmpb
	jeq	.Lnext
	/* a byte differs: d0 + 1 bytes from it on */
	subq.l	#1,a0
	subq.l	#1,a1
	move.b	#1,(a5,d2.w)
	moveq	#1,d3
.Lcpb:
	move.b	(a0)+,(a1)+
	dbra	d0,.Lcpb
	jra	.Lnext

	/* a long differs: d0 + 1 longs from it on, then the bytes */
.Ldiffl:
	subq.l	#4,a0
	subq.l	#4,a1
	move.b	#1,(a5,d2.w)
	moveq	#1,d3
	jra	.Lcpl

/* plain copy */
.Lcopy:
	move.w	d1,d0
	lsr.w	#2,d0
	jeq	.Ltail
	subq.w	#1,d0
.Lcpl:
	move.l	(a0)+,(a1)+
	dbra	d0,.Lcpl
.Ltail:
	and.w	#3,d1
	jeq	.Lnext
	subq.w	#1,d1
.Lcpt:
	move.b	(a0)+,(a1)+
	dbra	d1,.Lcpt

.Lnext:
	dbra	d4,.Lchunk

.Lrowdone:
	add.l	DPITCH(sp),a2
	add.l	SPITCH(sp),a3
	addq.l	#1,d6
	cmp.l	TILEH(sp),d6
	jne	1f
	moveq	#0,d6			| next tile row
	add.l	DIRTYPITCH(sp),a5
1:	subq.l	#1,d5
	jne	.Lrow

.Lend:
	move.l	d3,d0
	movem.l	(sp)+,d2-d6/a2-a5
	rts
