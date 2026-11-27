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
 * 68020 version of the delta block decoders of codec37.cpp, used by the Full
 * Throttle and The Dig movies: SmushDeltaBlocksDecoder::proc3WithoutFDFE(),
 * proc3WithFDFE(), proc4WithoutFDFE() and proc4WithFDFE() (not the Rebel
 * Assault 2 variant). Same output byte for byte.
 *
 * Per 4x4 block one code byte:
 *   0xFF            16 literal pixels (4 longs, rows 0..3)
 *   0xFE (FDFE)     proc3: four 2x2 blocks, one literal byte each
 *                   proc4: four rows, one literal byte each
 *   0xFD (FDFE)     one literal byte for the whole 4x4 block
 *   0x00 (proc4)    run: the next n+1 blocks (n = next byte) are copied from
 *                   the same place of the previous frame, across rows
 *   anything else   copy the 4x4 block at dst + offsetTable[code] + nextOffs
 *
 * The motion table is first turned into a table of 255 longs
 * (offsetTable[i] + nextOffs) on the stack, so a copy block costs one
 * add.l plus four long moves. The 68020 accepts misaligned longs.
 *
 * extern "C" void smushCodec37Proc_020(byte *dst, const byte *src,
 *     int32 nextOffs, int32 bw, int32 bh, int32 pitch,
 *     const int16 *offsetTable, int32 mode);
 * mode: bit 0 = with FDFE, bit 1 = proc4 (else proc3)
 *
 * Registers in the loops:
 *   a0 src, a1 dst, a2 long table, a3 bw, a4 copy source, a5 nextOffs
 *   d0 code (bits 8-15 stay 0: used as .w index), d1/d3 scratch,
 *   d2 rows left, d4 3*pitch, d5 2*pitch, d6 pitch, d7 blocks left in row
 */

	.text
	.even
	.globl	_smushCodec37Proc_020

#define C37_TABLE	(1024)
/* args after the table, movem.l d2-d7/a2-a5 (40 bytes) and the return address */
#define C37_DST	(C37_TABLE+44)
#define C37_SRC	(C37_TABLE+48)
#define C37_NEXT	(C37_TABLE+52)
#define C37_BW	(C37_TABLE+56)
#define C37_BH	(C37_TABLE+60)
#define C37_PITCH	(C37_TABLE+64)
#define C37_OFFS	(C37_TABLE+68)
#define C37_MODE	(C37_TABLE+72)

/* 4x4 copy from a4 to a1 */
	.macro	COPY4X4
	move.l	(a4),(a1)
	move.l	(a4,d6.l),(a1,d6.l)
	move.l	(a4,d5.l),(a1,d5.l)
	move.l	(a4,d4.l),(a1,d4.l)
	.endm

/* 16 literal pixels */
	.macro	LIT1X1
	move.l	(a0)+,(a1)
	move.l	(a0)+,(a1,d6.l)
	move.l	(a0)+,(a1,d5.l)
	move.l	(a0)+,(a1,d4.l)
	.endm

/* next source byte replicated into the 4 bytes of \dst (\tmp scratch) */
	.macro	REPL4	dst, tmp
	move.b	(a0)+,\dst
	move.b	\dst,\tmp
	lsl.w	#8,\dst
	move.b	\tmp,\dst
	move.w	\dst,\tmp
	swap	\dst
	move.w	\tmp,\dst
	.endm

/* next source byte replicated into the low word of \dst */
	.macro	REPL2	dst
	move.b	(a0)+,\dst
	lsl.w	#8,\dst
	move.b	-1(a0),\dst
	.endm

/* proc4 run of n+1 blocks copied from the previous frame; continues at
   \next, returns when the rows are used up (like the C code) */
	.macro	RUN	next
	moveq	#0,d1
	move.b	(a0)+,d1			/* dbf count = n: n + 1 blocks */
1:
	lea	(a1,a5.l),a4
	COPY4X4
	addq.l	#4,a1
	subq.l	#1,d7
	bne	2f
	add.l	d4,a1
	subq.l	#1,d2
	move.l	a3,d7
2:
	dbf	d1,1b
	tst.l	d2
	beq	.done
	bra	\next
	.endm

_smushCodec37Proc_020:
	movem.l	d2-d7/a2-a5,-(sp)
	lea	-C37_TABLE(sp),sp
	move.l	sp,a2				/* a2 = long table */

	/* table[i] = offsetTable[i] + nextOffs, i = 0..254 */
	move.l	C37_OFFS(sp),a0
	move.l	C37_NEXT(sp),d3
	move.l	d3,a5				/* a5 = nextOffs */
	move.l	a2,a1
	move.w	#254,d1
.mktab:
	move.w	(a0)+,d0
	ext.l	d0
	add.l	d3,d0
	move.l	d0,(a1)+
	dbf	d1,.mktab

	move.l	C37_DST(sp),a1
	move.l	C37_SRC(sp),a0
	move.l	C37_BW(sp),a3			/* a3 = bw (row reload) */
	move.l	C37_BH(sp),d2			/* d2 = rows of blocks */
	move.l	C37_PITCH(sp),d6		/* d6 = pitch */
	move.l	d6,d5
	add.l	d5,d5				/* d5 = 2 * pitch */
	move.l	d5,d4
	add.l	d6,d4				/* d4 = 3 * pitch */
	moveq	#0,d0
	tst.l	d2
	ble	.done
	cmp.l	#0,a3
	ble	.done
	move.l	C37_MODE(sp),d1
	subq.l	#1,d1
	bmi	.row3				/* 0: proc3 without FDFE */
	beq	.row3F				/* 1: proc3 with FDFE */
	subq.l	#1,d1
	beq	.row4				/* 2: proc4 without FDFE */
	bra	.row4F				/* 3: proc4 with FDFE */

/* ---- proc3WithoutFDFE -------------------------------------------- */
.row3:
	move.l	a3,d7
.blk3:
	move.b	(a0)+,d0
	cmp.b	#0xFF,d0
	beq	.lit3
	move.l	a1,a4
	add.l	(a2,d0.w*4),a4
	COPY4X4
.next3:
	addq.l	#4,a1
	subq.l	#1,d7
	bne	.blk3
	add.l	d4,a1
	subq.l	#1,d2
	bne	.row3
	bra	.done
.lit3:
	LIT1X1
	bra	.next3

/* ---- proc3WithFDFE ------------------------------------------------ */
.row3F:
	move.l	a3,d7
.blk3F:
	move.b	(a0)+,d0
	cmp.b	#0xFD,d0
	bcc	.spec3F				/* 0xFD..0xFF */
	move.l	a1,a4
	add.l	(a2,d0.w*4),a4
	COPY4X4
.next3F:
	addq.l	#4,a1
	subq.l	#1,d7
	bne	.blk3F
	add.l	d4,a1
	subq.l	#1,d2
	bne	.row3F
	bra	.done

.spec3F:
	cmp.b	#0xFE,d0
	beq	.lit2x2
	bcs	.lit4x4_3
	LIT1X1					/* 0xFF */
	bra	.next3F
.lit4x4_3:
	REPL4	d1, d3				/* 0xFD */
	move.l	d1,(a1)
	move.l	d1,(a1,d6.l)
	move.l	d1,(a1,d5.l)
	move.l	d1,(a1,d4.l)
	bra	.next3F
.lit2x2:
	/* 0xFE: p1 p2 on rows 0-1, p3 p4 on rows 2-3, each 2x2 */
	REPL2	d1
	swap	d1
	REPL2	d1				/* d1 = p1 p1 p2 p2 */
	REPL2	d3
	swap	d3
	REPL2	d3				/* d3 = p3 p3 p4 p4 */
	move.l	d1,(a1)
	move.l	d1,(a1,d6.l)
	move.l	d3,(a1,d5.l)
	move.l	d3,(a1,d4.l)
	bra	.next3F

/* ---- proc4WithoutFDFE -------------------------------------------- */
.row4:
	move.l	a3,d7
.blk4:
	move.b	(a0)+,d0
	beq	.run4				/* 0x00 */
	cmp.b	#0xFF,d0
	beq	.lit4
	move.l	a1,a4
	add.l	(a2,d0.w*4),a4
	COPY4X4
.next4:
	addq.l	#4,a1
	subq.l	#1,d7
	bne	.blk4
	add.l	d4,a1
	subq.l	#1,d2
	bne	.row4
	bra	.done
.lit4:
	LIT1X1
	bra	.next4
.run4:
	RUN	.blk4

/* ---- proc4WithFDFE ------------------------------------------------ */
.row4F:
	move.l	a3,d7
.blk4F:
	move.b	(a0)+,d0
	beq	.run4F				/* 0x00 */
	cmp.b	#0xFD,d0
	bcc	.spec4F				/* 0xFD..0xFF */
	move.l	a1,a4
	add.l	(a2,d0.w*4),a4
	COPY4X4
.next4F:
	addq.l	#4,a1
	subq.l	#1,d7
	bne	.blk4F
	add.l	d4,a1
	subq.l	#1,d2
	bne	.row4F
	bra	.done
.run4F:
	RUN	.blk4F

.spec4F:
	cmp.b	#0xFE,d0
	beq	.lit4x1
	bcs	.lit4x4_4
	LIT1X1					/* 0xFF */
	bra	.next4F
.lit4x4_4:
	REPL4	d1, d3				/* 0xFD */
	move.l	d1,(a1)
	move.l	d1,(a1,d6.l)
	move.l	d1,(a1,d5.l)
	move.l	d1,(a1,d4.l)
	bra	.next4F
.lit4x1:
	/* 0xFE: one literal byte per row */
	REPL4	d1, d3
	move.l	d1,(a1)
	REPL4	d1, d3
	move.l	d1,(a1,d6.l)
	REPL4	d1, d3
	move.l	d1,(a1,d5.l)
	REPL4	d1, d3
	move.l	d1,(a1,d4.l)
	bra	.next4F

.done:
	lea	C37_TABLE(sp),sp
	movem.l	(sp)+,d2-d7/a2-a5
	rts
