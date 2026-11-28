/* ScummVM-AGA - Install-ScummVM
 *
 * Floppy installer.  The ADFs carry one plain LHA archive cut into parts,
 * ScummVM-AGA.lha.1 on disk 1, .2 on disk 2 etc. (joined in order they
 * are a normal .lha).  The parts are read back to back as one stream, the
 * next one opened on volume "ScummVM-AGA-<n>:" so AmigaDOS asks for the
 * disk by itself.  Unpacked on the fly, lh5/lh0 only (all the converter
 * writes), CRC checked per file.
 *
 * From WB: ASL drawer requester, output in a CON: window, and optionally
 * "Assign ScummVM: <drawer>" in S:User-Startup (the "Play" icons in the
 * converter's game archives need it).
 *
 * Add-on sets (addon=1: ScummVM-Sierra, ...) have no top drawer, they go
 * straight into the installed ScummVM-AGA drawer, found via ScummVM: or
 * picked by hand.
 *
 * Shell: Install-ScummVM [DEST <drawer>] [FROM <drawer>] [ASSIGN|NOASSIGN] [YES]
 *   DEST   where to create "ScummVM-AGA", no requester
 *          (add-on set: the ScummVM-AGA drawer itself)
 *   FROM   drawer with Install-ScummVM.cfg and all the parts, instead of floppies
 *   YES    no questions, for scripts and tests
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <dos/rdargs.h>
#include <intuition/intuition.h>
#include <libraries/asl.h>
#include <workbench/startup.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/asl.h>

#include <string.h>

/* plain ASCII texts only, safe in ISO-8859-1 */
static const char version[] __attribute__((used)) = "$VER: Install-ScummVM 1.2 (27.11.2026) ScummVM-AGA";

/* for libnix's stkswap (-Wl,-u,___stkswap), WB only gives 4K
 * when the icon has no stack size */
unsigned long __stack = 32768;

/* opened by hand, not by libnix, so a missing one isn't fatal */
struct IntuitionBase *IntuitionBase = NULL;
struct Library *AslBase = NULL;

/* ------------------------------------------------------------------ */
/* output and requesters */

static BPTR s_out = 0;			/* Output(), or the CON: below */
static BPTR s_ownCon = 0;		/* own CON: window when started from WB */
static BOOL s_yes = FALSE;
static const char *s_title = "ScummVM-AGA: installation";

static void out(const char *s) {
	if (s_out)
		Write(s_out, (APTR)s, strlen(s));
}

static void outNum(ULONG n) {
	char b[12];
	int i = 11;
	b[i] = 0;
	do {
		b[--i] = (char)('0' + n % 10);
		n /= 10;
	} while (n && i > 0);
	out(b + i);
}

/* EasyRequest, 1 = first gadget .. 0 = last.
 * With YES or no intuition.library just print the text and answer 1 */
static LONG ask(const char *text, const char *gadgets, const char *arg1, const char *arg2) {
	struct EasyStruct es;
	APTR args[2];
	if (s_yes || !IntuitionBase) {
		out("\n");
		out(text);	/* %s not filled in, it's only for the log */
		out("\n");
		return 1;
	}
	es.es_StructSize = sizeof(es);
	es.es_Flags = 0;
	es.es_Title = (UBYTE *)s_title;
	es.es_TextFormat = (UBYTE *)text;
	es.es_GadgetFormat = (UBYTE *)gadgets;
	args[0] = (APTR)arg1;
	args[1] = (APTR)arg2;
	return EasyRequestArgs(NULL, &es, NULL, args);
}

static void fail(const char *text, const char *arg) {
	out("\nERROR: ");
	out(text);
	if (arg) {
		out(" ");
		out(arg);
	}
	out("\n");
	if (!s_yes && IntuitionBase)
		ask("%s\n%s", "Quit", text, arg ? arg : "");
}

/* ------------------------------------------------------------------ */
/* Install-ScummVM.cfg on disk 1 (written by scummvm-aga-dist), key=value:
 *   version  disks
 *   volume   disk n is <volume><n>:
 *   archive  part n is <archive>.<n>
 *   drawer   top drawer to create, empty for add-ons
 *   bytes    unpacked size, for the progress and the free space check
 *   addon=1 and name=<executable> on add-on sets only
 * only the first 1K is read, other keys are skipped */

static char cfgVersion[32] = "?";
static char cfgVolume[32] = "ScummVM-AGA-";
static char cfgArchive[32] = "ScummVM-AGA.lha";
static char cfgFolder[32] = "ScummVM-AGA";
static LONG cfgDisks = 1;
static ULONG cfgBytes = 0;
static BOOL cfgAddon = FALSE;
static char cfgName[32] = "";

static void cfgCopy(char *dst, const char *src, int max) {
	int i = 0;
	while (src[i] && src[i] != '\n' && src[i] != '\r' && i < max - 1) {
		dst[i] = src[i];
		i++;
	}
	dst[i] = 0;
}

static ULONG cfgNum(const char *s) {
	ULONG n = 0;
	while (*s >= '0' && *s <= '9')
		n = n * 10 + (ULONG)(*s++ - '0');
	return n;
}

static BOOL readConfig(const char *path) {
	static char buf[1024];
	BPTR fh = Open((STRPTR)path, MODE_OLDFILE);
	LONG n;
	char *line;
	if (!fh)
		return FALSE;
	n = Read(fh, buf, sizeof(buf) - 1);
	Close(fh);
	if (n <= 0)
		return FALSE;
	buf[n] = 0;
	for (line = buf; line && *line; ) {
		if (!strncmp(line, "version=", 8))
			cfgCopy(cfgVersion, line + 8, sizeof(cfgVersion));
		else if (!strncmp(line, "volume=", 7))
			cfgCopy(cfgVolume, line + 7, sizeof(cfgVolume));
		else if (!strncmp(line, "archive=", 8))
			cfgCopy(cfgArchive, line + 8, sizeof(cfgArchive));
		else if (!strncmp(line, "drawer=", 7))
			cfgCopy(cfgFolder, line + 7, sizeof(cfgFolder));
		else if (!strncmp(line, "disks=", 6))
			cfgDisks = (LONG)cfgNum(line + 6);
		else if (!strncmp(line, "bytes=", 6))
			cfgBytes = cfgNum(line + 6);
		else if (!strncmp(line, "addon=", 6))
			cfgAddon = cfgNum(line + 6) != 0;
		else if (!strncmp(line, "name=", 5))
			cfgCopy(cfgName, line + 5, sizeof(cfgName));
		line = strchr(line, '\n');
		if (line)
			line++;
	}
	return cfgDisks >= 1;
}

/* ------------------------------------------------------------------ */
/* input: the parts back to back */

static char s_from[256];		/* FROM or PROGDIR:, "" = the floppy volumes */
static LONG s_part = 0;			/* part open now, 1..cfgDisks */
static BPTR s_partFh = 0;
static UBYTE s_inBuf[8192];
static LONG s_inPos = 0, s_inLen = 0;
static BOOL s_inEnd = FALSE;
static BOOL s_abort = FALSE;

static void partPath(char *path, LONG part) {
	char num[12];
	int i = 11;
	num[i] = 0;
	do {
		num[--i] = (char)('0' + part % 10);
		part /= 10;
	} while (part);
	if (s_from[0]) {
		strcpy(path, s_from);
		AddPart((STRPTR)path, (STRPTR)cfgArchive, 200);
	} else {
		strcpy(path, cfgVolume);
		strcat(path, num + i);
		strcat(path, ":");
		strcat(path, cfgArchive);
	}
	strcat(path, ".");
	strcat(path, num + i);
}

static BOOL openNextPart(void) {
	char path[300];
	if (s_partFh) {
		Close(s_partFh);
		s_partFh = 0;
	}
	if (s_part >= cfgDisks) {
		s_inEnd = TRUE;
		return FALSE;
	}
	s_part++;
	partPath(path, s_part);
	if (!s_from[0]) {
		out("\nDisk ");
		outNum((ULONG)s_part);
		out(" of ");
		outNum((ULONG)cfgDisks);
		out("\n");
	}
	for (;;) {
		/* disk not in a drive: DOS puts up its own "insert volume"
		 * requester, ours below is for a Cancel there or a missing file */
		s_partFh = Open((STRPTR)path, MODE_OLDFILE);
		if (s_partFh)
			return TRUE;
		if (s_yes || ask("Cannot find the file\n%s\n\nInsert the right disk\nand choose \"Retry\".",
						 "Retry|Cancel", path, NULL) != 1) {
			fail("Installation stopped: missing", path);
			s_abort = TRUE;
			s_inEnd = TRUE;
			return FALSE;
		}
	}
}

/* -1 after the last part, or on error */
static int readByte(void) {
	while (s_inPos >= s_inLen) {
		if (s_inEnd)
			return -1;
		if (s_partFh) {
			s_inLen = Read(s_partFh, s_inBuf, sizeof(s_inBuf));
			s_inPos = 0;
			if (s_inLen < 0) {
				fail("Read error on the disk.", NULL);
				s_abort = TRUE;
				s_inEnd = TRUE;
				return -1;
			}
			if (s_inLen > 0)
				break;
		}
		if (!openNextPart())
			return -1;
	}
	return s_inBuf[s_inPos++];
}

static BOOL readBytes(UBYTE *dst, ULONG n) {
	while (n--) {
		int c = readByte();
		if (c < 0)
			return FALSE;
		*dst++ = (UBYTE)c;
	}
	return TRUE;
}

/* ------------------------------------------------------------------ */
/* LHA CRC-16 (CRC-16/ARC: 0xA001 reflected, starts at 0), over the unpacked data */

static UWORD s_crcTable[256];

static void crcInit(void) {
	UWORD i, j, r;
	for (i = 0; i < 256; i++) {
		r = i;
		for (j = 0; j < 8; j++)
			r = (r & 1) ? (UWORD)((r >> 1) ^ 0xA001) : (UWORD)(r >> 1);
		s_crcTable[i] = r;
	}
}

static UWORD crcUpdate(UWORD crc, const UBYTE *p, ULONG n) {
	while (n--)
		crc = (UWORD)(s_crcTable[(crc ^ *p++) & 0xFF] ^ (crc >> 8));
	return crc;
}

/* ------------------------------------------------------------------ */
/* output: 32K ring that is also the lh5 window, CRC + Write() per flush */

#define RING_SIZE 32768			/* multiple of the 8 KB lh5 dictionary */

static UBYTE s_ring[RING_SIZE];
static ULONG s_ringPos = 0;
static BPTR s_outFh = 0;
static UWORD s_crc = 0;
static ULONG s_done = 0, s_lastShown = 0;	/* bytes out so far, all files */
static BOOL s_writeError = FALSE;

static void showProgress(BOOL force) {
	if (!cfgBytes)
		return;
	if (force || s_done - s_lastShown >= 65536) {
		ULONG pct = cfgBytes > 0x1000000 ? s_done / (cfgBytes / 100) : s_done * 100 / cfgBytes;
		if (pct > 100)
			pct = 100;
		s_lastShown = s_done;
		out("\r");
		outNum(pct);
		out("%  ");
	}
}

static void flushRing(void) {
	if (!s_ringPos)
		return;
	s_crc = crcUpdate(s_crc, s_ring, s_ringPos);
	if (s_outFh && !s_writeError && Write(s_outFh, s_ring, (LONG)s_ringPos) != (LONG)s_ringPos)
		s_writeError = TRUE;
	s_done += s_ringPos;
	s_ringPos = 0;
	showProgress(FALSE);
}

/* ------------------------------------------------------------------ */
/* lh5: LZSS with an 8K window, Huffman coded blocks.  After Haruhiko Okumura's ar002 */

#define DICBIT 13
#define DICSIZ (1U << DICBIT)
#define MAXMATCH 256
#define THRESHOLD 3
#define NC (255 + MAXMATCH + 2 - THRESHOLD)	/* 510 */
#define CBIT 9
#define NP (DICBIT + 1)						/* 14 */
#define NT (16 + 3)							/* 19 */
#define PBIT 4
#define TBIT 5
#define NPT 0x80

static UWORD s_left[2 * NC - 1], s_right[2 * NC - 1];
static UBYTE s_cLen[NC], s_ptLen[NPT];
static UWORD s_cTable[4096], s_ptTable[256];
static UWORD s_bitbuf;
static UBYTE s_subbitbuf;
static int s_bitcount;
static ULONG s_compsize;				/* packed bytes left, fillbuf() feeds zeros after that */
static UWORD s_blocksize;
static BOOL s_badData;

static void fillbuf(int n) {
	s_bitbuf = (UWORD)(s_bitbuf << n);
	while (n > s_bitcount) {
		s_bitbuf |= (UWORD)(s_subbitbuf << (n -= s_bitcount));
		if (s_compsize != 0) {
			int c = readByte();
			s_compsize--;
			if (c < 0) {
				s_badData = TRUE;
				c = 0;
			}
			s_subbitbuf = (UBYTE)c;
		} else {
			s_subbitbuf = 0;
		}
		s_bitcount = 8;
	}
	s_bitbuf |= (UWORD)(s_subbitbuf >> (s_bitcount -= n));
}

static UWORD getbits(int n) {
	UWORD x = (UWORD)(s_bitbuf >> (16 - n));
	fillbuf(n);
	return x;
}

/* first 'tablebits' bits by direct lookup, longer codes go on in s_left/s_right */
static void makeTable(int nchar, const UBYTE *bitlen, int tablebits, UWORD *table) {
	UWORD count[17], weight[17], start[18], *p;
	unsigned i, k, len, ch, jutbits, avail, nextcode, mask;

	for (i = 1; i <= 16; i++)
		count[i] = 0;
	for (i = 0; i < (unsigned)nchar; i++) {
		if (bitlen[i] > 16) {
			s_badData = TRUE;
			return;
		}
		count[bitlen[i]]++;
	}
	start[1] = 0;
	for (i = 1; i <= 16; i++)
		start[i + 1] = (UWORD)(start[i] + (count[i] << (16 - i)));
	if (start[17] != 0) {		/* lengths must fill the code space, 1 << 16 wraps to 0 */
		s_badData = TRUE;
		return;
	}
	jutbits = 16 - tablebits;
	for (i = 1; i <= (unsigned)tablebits; i++) {
		start[i] >>= jutbits;
		weight[i] = (UWORD)(1U << (tablebits - i));
	}
	while (i <= 16) {
		weight[i] = (UWORD)(1U << (16 - i));
		i++;
	}
	i = start[tablebits + 1] >> jutbits;
	if (i != 0) {
		k = 1U << tablebits;
		while (i != k)
			table[i++] = 0;
	}
	avail = nchar;
	mask = 1U << (15 - tablebits);
	for (ch = 0; ch < (unsigned)nchar; ch++) {
		if ((len = bitlen[ch]) == 0)
			continue;
		nextcode = start[len] + weight[len];
		if (len <= (unsigned)tablebits) {
			if (nextcode > (1U << tablebits)) {
				s_badData = TRUE;
				return;
			}
			for (i = start[len]; i < nextcode; i++)
				table[i] = (UWORD)ch;
		} else {
			k = start[len];
			p = &table[k >> jutbits];
			i = len - tablebits;
			while (i != 0) {
				if (*p == 0) {
					if (avail >= 2 * NC - 1) {
						s_badData = TRUE;
						return;
					}
					s_right[avail] = s_left[avail] = 0;
					*p = (UWORD)avail++;
				}
				if (k & mask)
					p = &s_right[*p];
				else
					p = &s_left[*p];
				k <<= 1;
				i--;
			}
			*p = (UWORD)ch;
		}
		start[len] = (UWORD)nextcode;
	}
}

/* nn lengths, 3 bits each, 7 = more 1 bits follow (unary).
 * After iSpecial of them a 2 bit count of zero lengths */
static void readPtLen(int nn, int nbit, int iSpecial) {
	int i, c, n;
	unsigned mask;

	n = getbits(nbit);
	if (n == 0) {
		c = getbits(nbit);
		for (i = 0; i < nn; i++)
			s_ptLen[i] = 0;
		for (i = 0; i < 256; i++)
			s_ptTable[i] = (UWORD)c;
	} else {
		if (n > nn) {
			s_badData = TRUE;
			return;
		}
		i = 0;
		while (i < n) {
			c = s_bitbuf >> (16 - 3);
			if (c == 7) {
				mask = 1U << (16 - 1 - 3);
				while ((mask & s_bitbuf) && c < 16) {
					mask >>= 1;
					c++;
				}
			}
			fillbuf((c < 7) ? 3 : c - 3);
			s_ptLen[i++] = (UBYTE)c;
			if (i == iSpecial) {
				c = getbits(2);
				while (--c >= 0 && i < NPT)
					s_ptLen[i++] = 0;
			}
		}
		while (i < nn)
			s_ptLen[i++] = 0;
		makeTable(nn, s_ptLen, 8, s_ptTable);
	}
}

/* the NC literal/length code lengths, coded with the pt table.
 * 0, 1, 2 are runs of zeros: 1, 3-18, 20-531 */
static void readCLen(void) {
	int i, c, n;
	unsigned mask;

	n = getbits(CBIT);
	if (n == 0) {
		c = getbits(CBIT);
		for (i = 0; i < NC; i++)
			s_cLen[i] = 0;
		for (i = 0; i < 4096; i++)
			s_cTable[i] = (UWORD)c;
	} else {
		if (n > NC) {
			s_badData = TRUE;
			return;
		}
		i = 0;
		while (i < n && !s_badData) {
			c = s_ptTable[s_bitbuf >> (16 - 8)];
			if (c >= NT) {
				mask = 1U << (16 - 1 - 8);
				do {
					c = (s_bitbuf & mask) ? s_right[c] : s_left[c];
					mask >>= 1;
				} while (c >= NT && mask);
			}
			fillbuf(s_ptLen[c]);
			if (c <= 2) {
				if (c == 0)
					c = 1;
				else if (c == 1)
					c = getbits(4) + 3;
				else
					c = getbits(CBIT) + 20;
				while (--c >= 0 && i < NC)
					s_cLen[i++] = 0;
			} else {
				s_cLen[i++] = (UBYTE)(c - 2);
			}
		}
		while (i < NC)
			s_cLen[i++] = 0;
		makeTable(NC, s_cLen, 12, s_cTable);
	}
}

static unsigned decodeC(void) {
	unsigned j, mask;

	if (s_blocksize == 0) {
		/* new block: 16 bit symbol count, then the t, c and p tables */
		s_blocksize = getbits(16);
		readPtLen(NT, TBIT, 3);
		readCLen();
		readPtLen(NP, PBIT, -1);
		if (s_badData)
			return 0;
	}
	s_blocksize--;
	j = s_cTable[s_bitbuf >> (16 - 12)];
	if (j >= NC) {
		mask = 1U << (16 - 1 - 12);
		do {
			j = (s_bitbuf & mask) ? s_right[j] : s_left[j];
			mask >>= 1;
		} while (j >= NC && mask);
	}
	fillbuf(s_cLen[j]);
	return j;
}

/* match distance - 1: coded bit length j, then j-1 extra bits */
static unsigned decodeP(void) {
	unsigned j, mask;

	j = s_ptTable[s_bitbuf >> (16 - 8)];
	if (j >= NP) {
		mask = 1U << (16 - 1 - 8);
		do {
			j = (s_bitbuf & mask) ? s_right[j] : s_left[j];
			mask >>= 1;
		} while (j >= NP && mask);
	}
	fillbuf(s_ptLen[j]);
	if (j != 0)
		j = (1U << (j - 1)) + getbits((int)(j - 1));
	return j;
}

/* 'size' bytes into the ring.  FALSE on bad data or Ctrl-C */
static BOOL unpackLh5(ULONG packed, ULONG size) {
	ULONG left = size, n = 0;
	s_compsize = packed;
	s_bitbuf = 0;
	s_subbitbuf = 0;
	s_bitcount = 0;
	s_blocksize = 0;
	s_badData = FALSE;
	fillbuf(16);
	while (left > 0) {
		unsigned c = decodeC();
		if (s_badData)
			return FALSE;
		if (c <= 255) {
			s_ring[s_ringPos++] = (UBYTE)c;
			if (s_ringPos == RING_SIZE)
				flushRing();
			left--;
		} else {
			unsigned len = c - (256 - THRESHOLD);
			unsigned d = decodeP();
			ULONG from;
			if (len > left || d >= DICSIZ)
				return FALSE;
			from = (s_ringPos - d - 1) & (RING_SIZE - 1);
			left -= len;
			while (len--) {
				s_ring[s_ringPos++] = s_ring[from];
				from = (from + 1) & (RING_SIZE - 1);
				if (s_ringPos == RING_SIZE)
					flushRing();
			}
		}
		if (((++n) & 0xFFF) == 0 && (SetSignal(0, 0) & SIGBREAKF_CTRL_C))
			return FALSE;
	}
	/* skip packed bytes left over, normally none */
	while (s_compsize) {
		s_compsize--;
		if (readByte() < 0)
			return FALSE;
	}
	return !s_badData;
}

static BOOL copyStored(ULONG size) {
	while (size--) {
		int c = readByte();
		if (c < 0)
			return FALSE;
		s_ring[s_ringPos++] = (UBYTE)c;
		if (s_ringPos == RING_SIZE)
			flushRing();
	}
	return TRUE;
}

/* ------------------------------------------------------------------ */
/* archive entries, LHA level 1 headers only */

static char s_base[256];		/* archive paths are relative to this */

static ULONG rd32le(const UBYTE *p) {
	return (ULONG)p[0] | ((ULONG)p[1] << 8) | ((ULONG)p[2] << 16) | ((ULONG)p[3] << 24);
}

/* MS-DOS date/time -> DateStamp (days from 1.1.1978).
 * The (y & 3) leap year test is good until 2099 */
static void dosTimeToStamp(ULONG t, struct DateStamp *ds) {
	static const UWORD mdays[12] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 };
	LONG year = 1980 + (LONG)((t >> 25) & 0x7F), month = (LONG)((t >> 21) & 0x0F), day = (LONG)((t >> 16) & 0x1F);
	LONG days, y;
	if (month < 1 || month > 12)
		month = 1;
	if (day < 1)
		day = 1;
	days = 0;
	for (y = 1978; y < year; y++)
		days += ((y & 3) == 0) ? 366 : 365;
	days += mdays[month - 1] + day - 1;
	if (month > 2 && (year & 3) == 0)
		days++;
	ds->ds_Days = days;
	ds->ds_Minute = (LONG)(((t >> 11) & 0x1F) * 60 + ((t >> 5) & 0x3F));
	ds->ds_Tick = (LONG)((t & 0x1F) * 2 * TICKS_PER_SECOND);
}

/* mkdir -p of 'rel' under s_base, the last part only if 'all' */
static BOOL makeDirs(const char *rel, BOOL all) {
	char path[400];
	const char *p = rel;
	for (;;) {
		const char *slash = strchr(p, '/');
		if (!slash && !all)
			return TRUE;
		{
			char part[256];
			LONG n = slash ? (LONG)(slash - rel) : (LONG)strlen(rel);
			BPTR lock;
			if (n <= 0 || n >= (LONG)sizeof(part))
				return n == 0;
			memcpy(part, rel, (size_t)n);
			part[n] = 0;
			strcpy(path, s_base);
			if (!AddPart((STRPTR)path, (STRPTR)part, sizeof(path)))
				return FALSE;
			lock = Lock((STRPTR)path, ACCESS_READ);
			if (lock) {
				UnLock(lock);
			} else {
				lock = CreateDir((STRPTR)path);
				if (!lock)
					return FALSE;
				UnLock(lock);
			}
		}
		if (!slash)
			return TRUE;
		p = slash + 1;
	}
}

/* no volume names, absolute paths or ".." from the archive */
static BOOL safeName(const char *rel) {
	const char *p = rel;
	if (!*rel || strchr(rel, ':') || rel[0] == '/')
		return FALSE;
	while (p) {
		if (p[0] == '.' && p[1] == '.' && (p[2] == '/' || p[2] == 0))
			return FALSE;
		p = strchr(p, '/');
		if (p)
			p++;
	}
	return TRUE;
}

/* 1 = ok, 0 = end of archive, -1 = error */
static int extractEntry(void) {
	UBYTE h[256];
	char name[256], dir[256], rel[512], path[600];
	int c, headerSize, i;
	ULONG packed, size, time;
	UWORD crc, extSize;
	UBYTE sum = 0, attr;
	BOOL isDir, stored;

	c = readByte();
	if (c <= 0)
		return c == 0 ? 0 : -1;		/* header size 0 marks the end */
	headerSize = c;
	if (!readBytes(h, (ULONG)headerSize + 1))	/* checksum byte + header */
		return -1;
	for (i = 1; i <= headerSize; i++)
		sum = (UBYTE)(sum + h[i]);
	if (sum != h[0] || headerSize < 24 || h[19] != 1) {
		fail("Damaged archive (bad header).", NULL);
		return -1;
	}
	/* h[] starts at the checksum: method 1-5, packed 6, size 10, time 14,
	 * attr 18, level 19, name length 20, name 21, then CRC, OS id and the
	 * size of the first ext header.  Little endian */
	packed = rd32le(h + 6);
	size = rd32le(h + 10);
	time = rd32le(h + 14);
	attr = h[18];
	i = h[20];							/* name length */
	if (25 + i > headerSize) {			/* name, CRC, OS id, extended header size */
		fail("Damaged archive (name).", NULL);
		return -1;
	}
	memcpy(name, h + 21, (size_t)i);
	name[i] = 0;
	crc = (UWORD)(h[21 + i] | (h[22 + i] << 8));
	extSize = (UWORD)(h[24 + i] | (h[25 + i] << 8));
	dir[0] = 0;
	/* ext headers: type, data, size of the next one.  0x01 name, 0x02 drawer
	 * (0xFF as separator), others skipped.  They count in 'packed' */
	while (extSize) {
		UBYTE e[512];
		if (extSize < 3 || extSize > sizeof(e) || !readBytes(e, extSize)) {
			fail("Damaged archive (extended header).", NULL);
			return -1;
		}
		if (packed < extSize) {
			fail("Damaged archive (sizes).", NULL);
			return -1;
		}
		packed -= extSize;
		if (e[0] == 0x02 && (ULONG)extSize - 3 < sizeof(dir)) {
			ULONG k;
			for (k = 0; k < (ULONG)extSize - 3; k++)
				dir[k] = (char)(e[1 + k] == 0xFF ? '/' : e[1 + k]);
			dir[extSize - 3] = 0;
		} else if (e[0] == 0x01 && (ULONG)extSize - 3 < sizeof(name)) {
			memcpy(name, e + 1, (size_t)(extSize - 3));
			name[extSize - 3] = 0;
		}
		extSize = (UWORD)(e[extSize - 2] | (e[extSize - 1] << 8));
	}
	isDir = !memcmp(h + 1, "-lhd-", 5);
	stored = !memcmp(h + 1, "-lh0-", 5);
	if (!isDir && !stored && memcmp(h + 1, "-lh5-", 5)) {
		fail("Unsupported compression method in the archive.", NULL);
		return -1;
	}
	strcpy(rel, dir);
	if (!isDir) {
		if (rel[0] && rel[strlen(rel) - 1] != '/')
			strcat(rel, "/");
		strcat(rel, name);
	}
	while (rel[0] && rel[strlen(rel) - 1] == '/')
		rel[strlen(rel) - 1] = 0;
	if (!safeName(rel)) {
		fail("Invalid name in the archive:", rel);
		return -1;
	}
	strcpy(path, s_base);
	AddPart((STRPTR)path, (STRPTR)rel, sizeof(path));

	if (isDir) {
		if (!makeDirs(rel, TRUE)) {
			fail("Cannot create the drawer", path);
			return -1;
		}
		while (packed--)
			readByte();
		return 1;
	}

	out("\r\x9bK");					/* CSI K, wipes the % */
	out(rel);
	out("\n");
	if (!makeDirs(rel, FALSE)) {
		fail("Cannot create the drawer for", path);
		return -1;
	}
	SetProtection((STRPTR)path, 0);		/* an older install may have left it w/d protected */
	s_outFh = Open((STRPTR)path, MODE_NEWFILE);
	if (!s_outFh) {
		fail("Cannot write", path);
		return -1;
	}
	s_crc = 0;
	s_ringPos = 0;
	s_writeError = FALSE;
	if (stored ? !copyStored(size) : !unpackLh5(packed, size)) {
		Close(s_outFh);
		s_outFh = 0;
		if (!s_abort)
			fail(SetSignal(0, 0) & SIGBREAKF_CTRL_C ? "Installation stopped (Ctrl-C)." : "Damaged archive data in", path);
		return -1;
	}
	flushRing();
	Close(s_outFh);
	s_outFh = 0;
	if (s_writeError) {
		fail("Write error (disk full?):", path);
		return -1;
	}
	if (s_crc != crc) {
		fail("Bad CRC (damaged floppy?):", path);
		return -1;
	}
	{
		struct DateStamp ds;
		dosTimeToStamp(time, &ds);
		SetFileDate((STRPTR)path, &ds);
	}
	/* attr = Amiga protection bits, as the converter stores them */
	SetProtection((STRPTR)path, (LONG)attr & 0xFF);
	return 1;
}

/* ------------------------------------------------------------------ */
/* S:User-Startup.  Our Assign sits between ;BEGIN and ;END ScummVM-AGA,
 * an old block is dropped and the new one appended at the end.  The
 * previous file is kept as S:User-Startup.bak */

static const char *kBegin = ";BEGIN ScummVM-AGA";
static const char *kEnd = ";END ScummVM-AGA";

static BOOL writeStr(BPTR fh, const char *s) {
	const LONG n = (LONG)strlen(s);
	return Write(fh, (APTR)s, n) == n;
}

static BOOL updateUserStartup(const char *dest) {
	BPTR fh;
	LONG oldLen = 0;
	char *old = NULL, *p;
	BOOL ok = FALSE;

	fh = Open((STRPTR)"S:User-Startup", MODE_OLDFILE);
	if (fh) {
		Seek(fh, 0, OFFSET_END);
		oldLen = Seek(fh, 0, OFFSET_BEGINNING);
		if (oldLen > 0 && oldLen < 1000000) {
			old = (char *)AllocVec((ULONG)oldLen + 1, MEMF_ANY);
			if (old && Read(fh, old, oldLen) == oldLen)
				old[oldLen] = 0;
			else
				oldLen = -1;
		}
		Close(fh);
		if (oldLen < 0) {
			if (old)
				FreeVec(old);
			return FALSE;
		}
		if (old) {
			fh = Open((STRPTR)"S:User-Startup.bak", MODE_NEWFILE);
			if (fh) {
				Write(fh, old, oldLen);
				Close(fh);
			}
		}
	}
	fh = Open((STRPTR)"S:User-Startup", MODE_NEWFILE);
	if (fh) {
		ok = TRUE;
		/* copy all but our old block */
		BOOL skipping = FALSE;
		for (p = old; p && *p; ) {
			char *eol = strchr(p, '\n');
			LONG len = eol ? (LONG)(eol - p + 1) : (LONG)strlen(p);
			if (!strncmp(p, kBegin, strlen(kBegin)))
				skipping = TRUE;
			if (!skipping) {
				if (Write(fh, p, len) != len)
					ok = FALSE;
			} else if (!strncmp(p, kEnd, strlen(kEnd))) {
				skipping = FALSE;
			}
			p += len;
		}
		if (old && oldLen > 0 && old[oldLen - 1] != '\n')
			Write(fh, (APTR)"\n", 1);
		if (!writeStr(fh, kBegin) || !writeStr(fh, "\nAssign >NIL: ScummVM: \"") || !writeStr(fh, dest) ||
			!writeStr(fh, "\"\n") || !writeStr(fh, kEnd) || !writeStr(fh, "\n"))
			ok = FALSE;
		Close(fh);
	}
	if (old)
		FreeVec(old);
	return ok;
}

/* ------------------------------------------------------------------ */

static BOOL chooseBase(char *base, LONG size, const char *title) {
	struct FileRequester *fr;
	struct Process *me = (struct Process *)FindTask(NULL);
	APTR oldWin = me->pr_WindowPtr;
	const char *initial = "SYS:";
	BPTR lock;
	BOOL ok = FALSE;

	/* start in Work: if there is one.  pr_WindowPtr = -1, so no
	 * "insert volume" requester when there isn't */
	me->pr_WindowPtr = (APTR)-1;
	lock = Lock((STRPTR)"Work:", ACCESS_READ);
	me->pr_WindowPtr = oldWin;
	if (lock) {
		UnLock(lock);
		initial = "Work:";
	}
	strcpy(base, initial);
	if (!AslBase) {
		return ask("asl.library is not available:\ninstall into %s ?", "Install|Cancel", initial, NULL) == 1;
	}
	fr = (struct FileRequester *)AllocAslRequestTags(ASL_FileRequest,
		ASLFR_TitleText, (ULONG)title,
		ASLFR_PositiveText, (ULONG)"Install",
		ASLFR_NegativeText, (ULONG)"Cancel",
		ASLFR_DrawersOnly, TRUE,
		ASLFR_InitialDrawer, (ULONG)initial,
		ASLFR_InitialWidth, 420,
		ASLFR_InitialHeight, 240,
		TAG_DONE);
	if (!fr)
		return FALSE;
	if (AslRequest(fr, NULL)) {
		if (fr->fr_Drawer && fr->fr_Drawer[0] && strlen((char *)fr->fr_Drawer) < (size_t)size) {
			strcpy(base, (char *)fr->fr_Drawer);
		}
		ok = TRUE;
	}
	FreeAslRequest(fr);
	return ok;
}

/* real volume:path via NameFromLock(), so assigns like SYS: don't end up
 * in User-Startup */
static void fullPath(char *path, LONG size) {
	BPTR lock = Lock((STRPTR)path, ACCESS_READ);
	if (lock) {
		NameFromLock(lock, (STRPTR)path, size);
		UnLock(lock);
	}
}

#define TEMPLATE "DEST/K,FROM/K,ASSIGN/S,NOASSIGN/S,YES/S"
enum { ARG_DEST, ARG_FROM, ARG_ASSIGN, ARG_NOASSIGN, ARG_YES, ARG_COUNT };

int main(int argc, char **argv) {
	LONG args[ARG_COUNT] = { 0 };
	struct RDArgs *rda = NULL;
	char dest[300], cfgPath[300], kb[16];
	BOOL fromWb = (argc == 0), doAssign, ok = FALSE;
	int r, files = 0;
	BPTR lock;
	(void)argv;

	IntuitionBase = (struct IntuitionBase *)OpenLibrary((STRPTR)"intuition.library", 37);
	s_from[0] = 0;
	s_base[0] = 0;
	if (fromWb) {
		s_ownCon = Open((STRPTR)"CON:20/20/560/160/ScummVM-AGA: installation/AUTO/CLOSE/WAIT", MODE_NEWFILE);
		s_out = s_ownCon;
	} else {
		s_out = Output();
		rda = ReadArgs((STRPTR)TEMPLATE, args, NULL);
		if (!rda) {
			PrintFault(IoErr(), (STRPTR)"Install-ScummVM");
			goto done;
		}
		s_yes = args[ARG_YES] != 0;
		if (args[ARG_FROM])
			strncpy(s_from, (char *)args[ARG_FROM], sizeof(s_from) - 1);
		if (args[ARG_DEST])
			strncpy(s_base, (char *)args[ARG_DEST], sizeof(s_base) - 1);
	}
	crcInit();

	/* cfg from FROM, else from disk 1 next to the program */
	if (s_from[0]) {
		strcpy(cfgPath, s_from);
		AddPart((STRPTR)cfgPath, (STRPTR)"Install-ScummVM.cfg", sizeof(cfgPath));
	} else {
		strcpy(cfgPath, "PROGDIR:Install-ScummVM.cfg");
	}
	if (!readConfig(cfgPath)) {
		fail("Cannot find", cfgPath);
		goto done;
	}
	/* last part next to the program too (one disk, or the parts copied
	 * to HD)?  Then read from PROGDIR:, else from the ScummVM-AGA-<n>: volumes */
	if (!s_from[0]) {
		char p2[300];
		struct Process *me = (struct Process *)FindTask(NULL);
		APTR oldWin = me->pr_WindowPtr;
		strcpy(s_from, "PROGDIR:");
		partPath(p2, cfgDisks);
		me->pr_WindowPtr = (APTR)-1;
		lock = Lock((STRPTR)p2, ACCESS_READ);
		me->pr_WindowPtr = oldWin;
		if (lock)
			UnLock(lock);
		else
			s_from[0] = 0;
	}
	AslBase = s_yes ? NULL : OpenLibrary((STRPTR)"asl.library", 37);

	if (cfgAddon && !cfgName[0])
		strcpy(cfgName, "ScummVM");
	out("ScummVM-AGA ");
	out(cfgVersion);
	if (cfgAddon) {
		out(": adding ");
		out(cfgName);
		out("\n");
		s_title = "ScummVM-AGA: add-on";
	} else {
		out(": installation on the hard disk\n");
	}
	kb[0] = 0;
	{
		ULONG mb = (cfgBytes + 524288) / 1048576;
		char *q = kb + sizeof(kb) - 1;
		*q = 0;
		do {
			*--q = (char)('0' + mb % 10);
			mb /= 10;
		} while (mb);
		memmove(kb, q, strlen(q) + 1);
	}
	if (!s_base[0] && cfgAddon) {
		/* add-on: base install via ScummVM:, quietly if the assign is missing */
		struct Process *me = (struct Process *)FindTask(NULL);
		APTR oldWin = me->pr_WindowPtr;
		LONG choice;
		me->pr_WindowPtr = (APTR)-1;
		lock = Lock((STRPTR)"ScummVM:", ACCESS_READ);
		me->pr_WindowPtr = oldWin;
		if (lock) {
			NameFromLock(lock, (STRPTR)s_base, sizeof(s_base));
			UnLock(lock);
			choice = ask("Add %s to ScummVM-AGA\nin the drawer\n%s ?",
						 "Install|Other drawer...|Cancel", cfgName, s_base);
		} else {
			choice = ask("Cannot find ScummVM-AGA (no Assign ScummVM:).\n\n"
						 "Install the ScummVM-AGA-1, ... disks first,\n"
						 "or choose the ScummVM-AGA drawer\n"
						 "to add %s to.",
						 "Choose...|Cancel", cfgName, NULL);
			if (choice == 1)
				choice = 2;
		}
		if (choice == 0)
			goto done;
		if (choice == 2 && !chooseBase(s_base, sizeof(s_base), "Where is the ScummVM-AGA drawer?"))
			goto done;
	} else if (!s_base[0]) {
		if (ask("Installation of ScummVM-AGA %s\non the hard disk (%s MB).\n\n"
				"In the next window choose the drawer\n"
				"in which to create the \"ScummVM-AGA\" drawer.",
				"Continue|Cancel", cfgVersion, kb) != 1)
			goto done;
		if (!chooseBase(s_base, sizeof(s_base), "Where to create the ScummVM-AGA drawer?"))
			goto done;
	}
	fullPath(s_base, sizeof(s_base));
	strcpy(dest, s_base);
	if (cfgFolder[0])
		AddPart((STRPTR)dest, (STRPTR)cfgFolder, sizeof(dest));

	if (cfgAddon) {
		/* really the base drawer?  look for the ScummVM exe */
		char p2[400];
		strcpy(p2, dest);
		AddPart((STRPTR)p2, (STRPTR)"ScummVM", sizeof(p2));
		lock = Lock((STRPTR)p2, ACCESS_READ);
		if (lock)
			UnLock(lock);
		else if (ask("The drawer\n%s\nhas no ScummVM in it: is it really\nthe ScummVM-AGA drawer?",
					 "Install anyway|Cancel", dest, NULL) != 1)
			goto done;
	} else {
		/* already installed? */
		lock = Lock((STRPTR)dest, ACCESS_READ);
		if (lock) {
			UnLock(lock);
			if (ask("The drawer\n%s\nalready exists: update the files?\n(saved games and settings are kept)",
					"Update|Cancel", dest, NULL) != 1)
				goto done;
		}
	}
	/* rough free space check, size + 10% + 64K.  Only warns */
	lock = Lock((STRPTR)s_base, ACCESS_READ);
	if (!lock) {
		fail("Drawer not found:", s_base);
		goto done;
	}
	{
		/* Info() wants it longword aligned */
		static struct InfoData id __attribute__((aligned(4)));
		if (Info(lock, &id)) {
			ULONG freeKb = (ULONG)(id.id_NumBlocks - id.id_NumBlocksUsed) * (ULONG)(id.id_BytesPerBlock / 512) / 2;
			if (freeKb < cfgBytes / 1024 + cfgBytes / 10240 + 64) {
				UnLock(lock);
				if (ask("There seems to be not enough\nfree space on the chosen disk.\n\nContinue anyway?",
						"Continue|Cancel", NULL, NULL) != 1)
					goto done;
				lock = 0;
			}
		}
		if (lock)
			UnLock(lock);
	}

	out("Installing into ");
	out(dest);
	out("\n");
	if (!s_from[0] && cfgDisks > 1)
		out("When AmigaDOS asks for it, insert the disk it names.\n");
	s_part = 0;
	s_inEnd = FALSE;
	for (;;) {
		r = extractEntry();
		if (r <= 0)
			break;
		files++;
	}
	if (s_partFh) {
		Close(s_partFh);
		s_partFh = 0;
	}
	if (r < 0)
		goto done;
	showProgress(TRUE);
	out("\n");
	outNum((ULONG)files);
	out(" files installed.\n");

	/* Assign ScummVM:, not for add-ons, with YES only if ASSIGN is given.
	 * AssignLock() for this boot (it owns the lock when it works),
	 * User-Startup for the next ones */
	if (args[ARG_NOASSIGN] || cfgAddon)
		doAssign = FALSE;
	else if (args[ARG_ASSIGN] || s_yes)
		doAssign = args[ARG_ASSIGN] != 0;
	else
		doAssign = ask("Add the command\n\n  Assign ScummVM: \"%s\"\n\nto S:User-Startup?\n\n"
					   "The \"Play\" icons of the game LHA archives\n"
					   "made by the ScummVM-AGA Converter need it.",
					   "Yes|No", dest, NULL) == 1;
	if (doAssign) {
		lock = Lock((STRPTR)dest, ACCESS_READ);
		if (lock && !AssignLock((STRPTR)"ScummVM", lock))
			UnLock(lock);
		if (updateUserStartup(dest))
			out("Assign ScummVM: added to S:User-Startup.\n");
		else
			fail("Cannot update S:User-Startup.", NULL);
	}
	ok = TRUE;
	out("\nInstallation complete.\n");
	if (!s_yes && IntuitionBase) {
		if (cfgAddon)
			ask("%s is installed in\n%s", "OK", cfgName, dest);
		else
			ask("ScummVM-AGA is installed in\n%s\n\nSee README-AGA.txt in the drawer for the instructions.", "OK", dest, NULL);
	}

done:
	if (s_partFh)
		Close(s_partFh);
	if (!ok)
		out("\nInstallation not completed.\n");
	if (rda)
		FreeArgs(rda);
	if (AslBase)
		CloseLibrary(AslBase);
	if (s_ownCon)
		Close(s_ownCon);
	if (IntuitionBase)
		CloseLibrary((struct Library *)IntuitionBase);
	return ok ? 0 : 10;
}
