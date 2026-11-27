/* ScummVM-AGA - Installa
 *
 * Installs ScummVM-AGA from the floppy disks (ADF) onto the hard disk.
 *
 * The disks hold a normal LHA archive split into parts: ScummVM-AGA.lha.1
 * on disk 1, .2 on disk 2, ...  The parts are read one after the other as a
 * single stream: when a part ends, the next one is opened on the volume
 * "ScummVM-AGA-<n>:", so AmigaDOS itself asks for the next disk.  The
 * archive is unpacked on the fly (lh5 and lh0, as written by the
 * ScummVM-AGA converter tools), checking the CRC of every file.
 *
 * Started from Workbench: requester for the destination drawer (asl.library),
 * progress in a console window, and on request an
 * "Assign ScummVM: <drawer>" in S:User-Startup (used by the "Gioca" icons
 * that the converter puts in the LHA archives of the games).
 *
 * Add-on sets (Installa.cfg with aggiunta=1: ScummVM-Sierra, ...) have no
 * top drawer in their archive: they are unpacked into the installed
 * ScummVM-AGA drawer, found through "ScummVM:" (or chosen by the user).
 *
 * From the Shell: Installa [DEST <drawer>] [FROM <drawer>] [ASSIGN|NOASSIGN] [YES]
 *   DEST:  drawer in which to create "ScummVM-AGA" (no requester); for an
 *          add-on set, the ScummVM-AGA drawer itself
 *   FROM:  drawer holding Installa.cfg and all the parts (instead of the disks)
 *   YES:   no questions (for scripts and tests)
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

/* Messages are ISO-8859-1 (the Amiga character set): accented letters are
 * written as escapes, e.g. "\xe8" for e grave. */
static const char version[] __attribute__((used)) = "$VER: Installa 1.1 (27.11.2026) ScummVM-AGA";

/* Stack for libnix's stack swapping code (linked with -Wl,-u,___stkswap):
 * Workbench gives only 4 KB to programs without a stack size in the icon. */
unsigned long __stack = 32768;

/* Opened by hand (not by libnix), so that the program also runs without them */
struct IntuitionBase *IntuitionBase = NULL;
struct Library *AslBase = NULL;

/* ------------------------------------------------------------------ */
/* Messages                                                            */

static BPTR s_out = 0;			/* console */
static BPTR s_ownCon = 0;		/* console window opened by us (Workbench) */
static BOOL s_yes = FALSE;		/* YES: no questions */
static const char *s_title = "ScummVM-AGA: installazione";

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

/* Requester; returns the number of the gadget (1 = first, 0 = last), as EasyRequest.
 * With YES or without Intuition, answers with the first gadget. */
static LONG ask(const char *text, const char *gadgets, const char *arg1, const char *arg2) {
	struct EasyStruct es;
	APTR args[2];
	if (s_yes || !IntuitionBase) {
		out("\n");
		out(text);	/* arguments not expanded: only for logs */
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
	out("\nERRORE: ");
	out(text);
	if (arg) {
		out(" ");
		out(arg);
	}
	out("\n");
	if (!s_yes && IntuitionBase)
		ask("%s\n%s", "Esci", text, arg ? arg : "");
}

/* ------------------------------------------------------------------ */
/* Configuration (Installa.cfg on disk 1)                              */

static char cfgVersion[32] = "?";
static char cfgVolume[32] = "ScummVM-AGA-";
static char cfgArchive[32] = "ScummVM-AGA.lha";
static char cfgFolder[32] = "ScummVM-AGA";
static LONG cfgDisks = 1;
static ULONG cfgBytes = 0;
static BOOL cfgAddon = FALSE;			/* add-on set: unpacked into the ScummVM-AGA drawer */
static char cfgName[32] = "";			/* add-on: the executable */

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
		if (!strncmp(line, "versione=", 9))
			cfgCopy(cfgVersion, line + 9, sizeof(cfgVersion));
		else if (!strncmp(line, "volume=", 7))
			cfgCopy(cfgVolume, line + 7, sizeof(cfgVolume));
		else if (!strncmp(line, "archivio=", 9))
			cfgCopy(cfgArchive, line + 9, sizeof(cfgArchive));
		else if (!strncmp(line, "cartella=", 9))
			cfgCopy(cfgFolder, line + 9, sizeof(cfgFolder));
		else if (!strncmp(line, "dischi=", 7))
			cfgDisks = (LONG)cfgNum(line + 7);
		else if (!strncmp(line, "byte=", 5))
			cfgBytes = cfgNum(line + 5);
		else if (!strncmp(line, "aggiunta=", 9))
			cfgAddon = cfgNum(line + 9) != 0;
		else if (!strncmp(line, "nome=", 5))
			cfgCopy(cfgName, line + 5, sizeof(cfgName));
		line = strchr(line, '\n');
		if (line)
			line++;
	}
	return cfgDisks >= 1;
}

/* ------------------------------------------------------------------ */
/* Input: the parts of the archive, one after the other                */

static char s_from[256];		/* FROM drawer, or "" for the disk volumes */
static LONG s_part = 0;			/* part being read (1..cfgDisks) */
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
		out("\nDischetto ");
		outNum((ULONG)s_part);
		out(" di ");
		outNum((ULONG)cfgDisks);
		out("\n");
	}
	for (;;) {
		/* without the disk in a drive, AmigaDOS asks to insert the volume */
		s_partFh = Open((STRPTR)path, MODE_OLDFILE);
		if (s_partFh)
			return TRUE;
		if (s_yes || ask("Non trovo il file\n%s\n\nInserisci il dischetto giusto\ne scegli \"Riprova\".",
						 "Riprova|Annulla", path, NULL) != 1) {
			fail("Installazione interrotta: manca", path);
			s_abort = TRUE;
			s_inEnd = TRUE;
			return FALSE;
		}
	}
}

/* Next byte of the archive, -1 at the end of the last part (or on errors) */
static int readByte(void) {
	while (s_inPos >= s_inLen) {
		if (s_inEnd)
			return -1;
		if (s_partFh) {
			s_inLen = Read(s_partFh, s_inBuf, sizeof(s_inBuf));
			s_inPos = 0;
			if (s_inLen < 0) {
				fail("Errore di lettura dal dischetto.", NULL);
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
/* CRC-16 (LHA: polynomial 0xA001, reflected)                          */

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
/* Output file, with a 32 KB ring buffer (also the lh5 dictionary)     */

#define RING_SIZE 32768			/* multiple of the 8 KB lh5 dictionary */

static UBYTE s_ring[RING_SIZE];
static ULONG s_ringPos = 0;
static BPTR s_outFh = 0;
static UWORD s_crc = 0;
static ULONG s_done = 0, s_lastShown = 0;	/* bytes written, all files */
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
/* lh5 decoder (LZSS + Huffman, after Haruhiko Okumura's ar002)        */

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
static ULONG s_compsize;				/* compressed bytes still to read */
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
	if (start[17] != 0) {		/* (1 << 16) in 16 bits */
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

/* Unpacks 'size' bytes into the ring/output; FALSE on bad data or Ctrl-C */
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
	/* the rest of the packed data (normally none) */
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
/* Archive entries                                                     */

static char s_base[256];		/* drawer that receives the archive */

static ULONG rd32le(const UBYTE *p) {
	return (ULONG)p[0] | ((ULONG)p[1] << 8) | ((ULONG)p[2] << 16) | ((ULONG)p[3] << 24);
}

/* MS-DOS date/time -> AmigaDOS DateStamp (days since 1.1.1978) */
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

/* Creates the drawers of 'path' (relative to s_base), the last one included if 'all' */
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

/* One entry; returns 1 = ok, 0 = end of archive, -1 = error */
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
		return c == 0 ? 0 : -1;		/* 0: end of archive */
	headerSize = c;
	if (!readBytes(h, (ULONG)headerSize + 1))	/* checksum byte + header */
		return -1;
	for (i = 1; i <= headerSize; i++)
		sum = (UBYTE)(sum + h[i]);
	if (sum != h[0] || headerSize < 24 || h[19] != 1) {
		fail("Archivio danneggiato (intestazione non valida).", NULL);
		return -1;
	}
	/* h[] = header without its first byte: method at h[1] */
	packed = rd32le(h + 6);
	size = rd32le(h + 10);
	time = rd32le(h + 14);
	attr = h[18];
	i = h[20];							/* name length */
	if (25 + i > headerSize) {			/* name, CRC, OS id, extended header size */
		fail("Archivio danneggiato (nome).", NULL);
		return -1;
	}
	memcpy(name, h + 21, (size_t)i);
	name[i] = 0;
	crc = (UWORD)(h[21 + i] | (h[22 + i] << 8));
	extSize = (UWORD)(h[24 + i] | (h[25 + i] << 8));
	dir[0] = 0;
	/* extended headers (level 1): directory (0x02) and name (0x01) */
	while (extSize) {
		UBYTE e[512];
		if (extSize < 3 || extSize > sizeof(e) || !readBytes(e, extSize)) {
			fail("Archivio danneggiato (intestazione estesa).", NULL);
			return -1;
		}
		if (packed < extSize) {
			fail("Archivio danneggiato (dimensioni).", NULL);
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
		fail("Metodo di compressione non gestito nell'archivio.", NULL);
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
		fail("Nome non valido nell'archivio:", rel);
		return -1;
	}
	strcpy(path, s_base);
	AddPart((STRPTR)path, (STRPTR)rel, sizeof(path));

	if (isDir) {
		if (!makeDirs(rel, TRUE)) {
			fail("Non riesco a creare il cassetto", path);
			return -1;
		}
		while (packed--)
			readByte();
		return 1;
	}

	out("\r\x9bK");					/* CSI K: clears the progress */
	out(rel);
	out("\n");
	if (!makeDirs(rel, FALSE)) {
		fail("Non riesco a creare il cassetto per", path);
		return -1;
	}
	SetProtection((STRPTR)path, 0);		/* may be write/delete protected from an old installation */
	s_outFh = Open((STRPTR)path, MODE_NEWFILE);
	if (!s_outFh) {
		fail("Non riesco a scrivere", path);
		return -1;
	}
	s_crc = 0;
	s_ringPos = 0;
	s_writeError = FALSE;
	if (stored ? !copyStored(size) : !unpackLh5(packed, size)) {
		Close(s_outFh);
		s_outFh = 0;
		if (!s_abort)
			fail(SetSignal(0, 0) & SIGBREAKF_CTRL_C ? "Installazione interrotta (Ctrl-C)." : "Dati dell'archivio danneggiati in", path);
		return -1;
	}
	flushRing();
	Close(s_outFh);
	s_outFh = 0;
	if (s_writeError) {
		fail("Errore di scrittura (disco pieno?):", path);
		return -1;
	}
	if (s_crc != crc) {
		fail("CRC errato (dischetto rovinato?):", path);
		return -1;
	}
	{
		struct DateStamp ds;
		dosTimeToStamp(time, &ds);
		SetFileDate((STRPTR)path, &ds);
	}
	SetProtection((STRPTR)path, (LONG)attr & 0xFF);
	return 1;
}

/* ------------------------------------------------------------------ */
/* S:User-Startup                                                      */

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
		/* backup of the original */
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
		/* old contents without our previous block */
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

	/* "Work:" if it exists, without "insert volume" requesters */
	me->pr_WindowPtr = (APTR)-1;
	lock = Lock((STRPTR)"Work:", ACCESS_READ);
	me->pr_WindowPtr = oldWin;
	if (lock) {
		UnLock(lock);
		initial = "Work:";
	}
	strcpy(base, initial);
	if (!AslBase) {
		return ask("asl.library non disponibile:\ninstallo in %s ?", "Installa|Annulla", initial, NULL) == 1;
	}
	fr = (struct FileRequester *)AllocAslRequestTags(ASL_FileRequest,
		ASLFR_TitleText, (ULONG)title,
		ASLFR_PositiveText, (ULONG)"Installa",
		ASLFR_NegativeText, (ULONG)"Annulla",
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

/* Full path of a drawer (e.g. "Work:" -> "Work:", "Work:Giochi") */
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
		s_ownCon = Open((STRPTR)"CON:20/20/560/160/ScummVM-AGA: installazione/AUTO/CLOSE/WAIT", MODE_NEWFILE);
		s_out = s_ownCon;
	} else {
		s_out = Output();
		rda = ReadArgs((STRPTR)TEMPLATE, args, NULL);
		if (!rda) {
			PrintFault(IoErr(), (STRPTR)"Installa");
			goto done;
		}
		s_yes = args[ARG_YES] != 0;
		if (args[ARG_FROM])
			strncpy(s_from, (char *)args[ARG_FROM], sizeof(s_from) - 1);
		if (args[ARG_DEST])
			strncpy(s_base, (char *)args[ARG_DEST], sizeof(s_base) - 1);
	}
	crcInit();

	/* Installa.cfg: next to the parts (FROM) or next to the program (disk 1) */
	if (s_from[0]) {
		strcpy(cfgPath, s_from);
		AddPart((STRPTR)cfgPath, (STRPTR)"Installa.cfg", sizeof(cfgPath));
	} else {
		strcpy(cfgPath, "PROGDIR:Installa.cfg");
	}
	if (!readConfig(cfgPath)) {
		fail("Non trovo", cfgPath);
		goto done;
	}
	/* All the parts in the program's drawer (single disk, or disks copied
	 * to the hard disk)?  Otherwise from the volumes ScummVM-AGA-<n>: */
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
		out(": aggiunta di ");
		out(cfgName);
		out("\n");
		s_title = "ScummVM-AGA: aggiunta";
	} else {
		out(": installazione sul disco rigido\n");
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
		/* the installed ScummVM-AGA drawer, from its Assign */
		struct Process *me = (struct Process *)FindTask(NULL);
		APTR oldWin = me->pr_WindowPtr;
		LONG choice;
		me->pr_WindowPtr = (APTR)-1;
		lock = Lock((STRPTR)"ScummVM:", ACCESS_READ);
		me->pr_WindowPtr = oldWin;
		if (lock) {
			NameFromLock(lock, (STRPTR)s_base, sizeof(s_base));
			UnLock(lock);
			choice = ask("Aggiungo %s a ScummVM-AGA\nnel cassetto\n%s ?",
						 "Installa|Altro cassetto...|Annulla", cfgName, s_base);
		} else {
			choice = ask("Non trovo ScummVM-AGA (manca l'Assign ScummVM:).\n\n"
						 "Installa prima i dischetti ScummVM-AGA-1, ...\n"
						 "oppure scegli il cassetto di ScummVM-AGA\n"
						 "a cui aggiungere %s.",
						 "Scegli...|Annulla", cfgName, NULL);
			if (choice == 1)
				choice = 2;
		}
		if (choice == 0)
			goto done;
		if (choice == 2 && !chooseBase(s_base, sizeof(s_base), "Dov'\xe8 il cassetto ScummVM-AGA?"))
			goto done;
	} else if (!s_base[0]) {
		if (ask("Installazione di ScummVM-AGA %s\nsul disco rigido (%s MB).\n\n"
				"Nella finestra che segue scegli il cassetto\n"
				"in cui creare il cassetto \"ScummVM-AGA\".",
				"Continua|Annulla", cfgVersion, kb) != 1)
			goto done;
		if (!chooseBase(s_base, sizeof(s_base), "Dove creare il cassetto ScummVM-AGA?"))
			goto done;
	}
	fullPath(s_base, sizeof(s_base));
	strcpy(dest, s_base);
	if (cfgFolder[0])
		AddPart((STRPTR)dest, (STRPTR)cfgFolder, sizeof(dest));

	if (cfgAddon) {
		/* the base must be there: its ScummVM executable */
		char p2[400];
		strcpy(p2, dest);
		AddPart((STRPTR)p2, (STRPTR)"ScummVM", sizeof(p2));
		lock = Lock((STRPTR)p2, ACCESS_READ);
		if (lock)
			UnLock(lock);
		else if (ask("Nel cassetto\n%s\nnon c'\xe8 ScummVM: \xe8 davvero il cassetto\ndi ScummVM-AGA?",
					 "Installa comunque|Annulla", dest, NULL) != 1)
			goto done;
	} else {
		/* Already installed? */
		lock = Lock((STRPTR)dest, ACCESS_READ);
		if (lock) {
			UnLock(lock);
			if (ask("Il cassetto\n%s\nesiste gi\xe0: aggiorno i file?\n(salvataggi e impostazioni restano)",
					"Aggiorna|Annulla", dest, NULL) != 1)
				goto done;
		}
	}
	/* Free space */
	lock = Lock((STRPTR)s_base, ACCESS_READ);
	if (!lock) {
		fail("Cassetto non trovato:", s_base);
		goto done;
	}
	{
		static struct InfoData id __attribute__((aligned(4)));
		if (Info(lock, &id)) {
			ULONG freeKb = (ULONG)(id.id_NumBlocks - id.id_NumBlocksUsed) * (ULONG)(id.id_BytesPerBlock / 512) / 2;
			if (freeKb < cfgBytes / 1024 + cfgBytes / 10240 + 64) {
				UnLock(lock);
				if (ask("Sul disco scelto lo spazio libero\nsembra insufficiente.\n\nContinuo comunque?",
						"Continua|Annulla", NULL, NULL) != 1)
					goto done;
				lock = 0;
			}
		}
		if (lock)
			UnLock(lock);
	}

	out("Installo in ");
	out(dest);
	out("\n");
	if (!s_from[0] && cfgDisks > 1)
		out("Quando AmigaDOS lo chiede, inserisci il dischetto indicato.\n");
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
	out(" file installati.\n");

	/* Assign ScummVM: (add-ons: already there) */
	if (args[ARG_NOASSIGN] || cfgAddon)
		doAssign = FALSE;
	else if (args[ARG_ASSIGN] || s_yes)
		doAssign = args[ARG_ASSIGN] != 0;
	else
		doAssign = ask("Aggiungo a S:User-Startup il comando\n\n  Assign ScummVM: \"%s\"\n\n"
					   "Serve alle icone \"Gioca\" degli archivi LHA\n"
					   "dei giochi creati dal Convertitore ScummVM-AGA.",
					   "S\xec|No", dest, NULL) == 1;
	if (doAssign) {
		lock = Lock((STRPTR)dest, ACCESS_READ);
		if (lock && !AssignLock((STRPTR)"ScummVM", lock))
			UnLock(lock);
		if (updateUserStartup(dest))
			out("Assign ScummVM: aggiunto a S:User-Startup.\n");
		else
			fail("Non riesco ad aggiornare S:User-Startup.", NULL);
	}
	ok = TRUE;
	out("\nInstallazione completata.\n");
	if (!s_yes && IntuitionBase) {
		if (cfgAddon)
			ask("%s \xe8 installato in\n%s", "OK", cfgName, dest);
		else
			ask("ScummVM-AGA \xe8 installato in\n%s\n\nLeggi README-AGA.txt nel cassetto per le istruzioni.", "OK", dest, NULL);
	}

done:
	if (s_partFh)
		Close(s_partFh);
	if (!ok)
		out("\nInstallazione non completata.\n");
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
