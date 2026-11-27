#!/usr/bin/env python3
"""Generates convertitore/src/gamedb.inc from ScummVM's detection tables.

Usage: gen_gamedb.py <scummvm source> <varianti.txt> <out gamedb.inc>

For every game variant of the engines we know (supported or not) it writes
the files that identify it (name and size, as in the AdvancedDetector
tables), the gameid, title, platform, flags, the engine and, for variants
the Amiga AGA port cannot run, the reason.  The converter uses it to find
the game in a ZIP, pick the executable and give the drawer a real title.

varianti.txt: one line per executable "<dir> <Executable> <set> <engine,engine,...> <data> <description>".
"""
import os
import re
import sys

SRC, GROUPS, OUT = sys.argv[1:4]

# Engines (or subengines, from their #ifdef ENABLE_xxx blocks) that exist in
# ScummVM but cannot run on the port, with the reason shown to the user.
UNSUPPORTED = {
    'sci32': 'grafica a 640x480 / 16 bit',
    'agos2': 'grafica a 640x480 (AGOS 2)',
    'ihnm': 'grafica a 640x480',
    'lol': 'gioco di ruolo, non incluso',
    'eob': 'gioco di ruolo, non incluso',
    'touche': 'grafica a 640x400',
    'mortevielle': 'grafica a 640x400',
    'sword1': 'grafica a 640x480',
    'sword2': 'grafica a 640x480',
    'toon': 'grafica a 640x400',
    'groovie': 'grafica a 640x480',
    'neverhood': 'grafica a 640x480',
    'prince': 'grafica a 640x480',
    'composer': 'grafica a 640x480',
    'avalanche': 'grafica a 640x200',
    'hopkins': 'grafica a 16 bit',
    'tony': 'grafica a 16 bit',
    'myst3': 'grafica 3D',
    'grim': 'grafica 3D',
    'mohawk': 'grafica a 640x480',
    'pegasus': 'grafica a 16 bit',
    'bladerunner': 'grafica a 16 bit',
    'zvision': 'grafica a 16 bit',
    'titanic': 'grafica a 16 bit',
    'stark': 'grafica 3D',
    'saga2': 'grafica a 640x480',
    'asylum': 'grafica a 640x480',
    'buried': 'grafica a 16 bit',
    'private': 'grafica a 640x480',
    'petka': 'grafica a 16 bit',
    'trecision': 'grafica a 16 bit',
    'twine': 'grafica a 640x480',
    'nancy': 'grafica a 16 bit',
    'gnap': 'grafica a 640x480',
    'lastexpress': 'grafica a 16 bit',
    'cryomni3d': 'grafica a 16 bit',
    'pink': 'grafica a 640x480',
    'supernova': 'grafica a 640x480 in alcune scene',
}
# gameids of supported engines that the port cannot show
UNSUPPORTED_GAMES = {
    ('parallaction', 'bra'): 'grafica a 640x400',
    ('tinsel', 'dw2'): 'grafica a 640x480',
    ('tinsel', 'noir'): 'grafica a 16 bit',
    ('sherlock', 'rosetattoo'): 'grafica a 640x480',
    ('illusions', 'bbdou'): 'grafica a 640x480',
    ('gob', 'woodruff'): 'grafica a 640x480',
    ('gob', 'urban'): 'grafica a 640x480',
    ('gob', 'dynasty'): 'grafica a 640x480',
    ('gob', 'dynastywood'): 'grafica a 640x480',
    ('gob', 'adibou2'): 'grafica a 640x480',
    ('gob', 'adibou3'): 'grafica a 640x480',
    ('gob', 'adi4'): 'grafica a 640x480',
    ('gob', 'adi5'): 'grafica a 640x480',
    ('gob', 'playtoons1'): 'grafica a 640x480',
    ('gob', 'playtoons2'): 'grafica a 640x480',
    ('gob', 'playtoons3'): 'grafica a 640x480',
    ('gob', 'playtoons4'): 'grafica a 640x480',
    ('gob', 'playtoons5'): 'grafica a 640x480',
    ('gob', 'playtnck1'): 'grafica a 640x480',
    ('gob', 'playtnck2'): 'grafica a 640x480',
    ('gob', 'playtnck3'): 'grafica a 640x480',
    ('gob', 'bambou'): 'grafica a 640x480',
    ('agos', 'feeble'): 'grafica a 640x480',
    ('agos', 'dimp'): 'grafica a 640x480',
    ('agos', 'jumble'): 'grafica a 640x480',
    ('agos', 'puzzle'): 'grafica a 640x480',
    ('agos', 'swampy'): 'grafica a 640x480',
    ('saga', 'ihnm'): 'grafica a 640x480',
    ('kyra', 'lol'): 'gioco di ruolo, non incluso',
    ('kyra', 'eob'): 'gioco di ruolo, non incluso',
    ('kyra', 'eob2'): 'gioco di ruolo, non incluso',
}



def sci32_games():
    """SCI games flagged isSci32 in ScummVM's gameIdStrToEnum (refused without ENABLE_SCI32)."""
    path = os.path.join(SRC, 'engines', 'sci', 'detection_internal.cpp')
    if not os.path.exists(path):
        return set()
    return set(re.findall(r'\{\s*"(\w+)"\s*,\s*"[^"]*"\s*,\s*GID_\w+\s*,\s*true\s*,', open(path, encoding='latin-1').read()))


SCI32 = None


def entry_reason(engine, gameid, block):
    """Variants of supported games that need more than 320 pixels or 8 bit,
    or that ScummVM itself does not run (ADGF_UNSUPPORTED, GAME_NOT_IMPLEMENTED)."""
    global SCI32
    if 'ADGF_UNSUPPORTED' in block or 'GAME_NOT_IMPLEMENTED' in block:
        return 'versione non supportata neanche da ScummVM'
    if engine == 'sci':
        if SCI32 is None:
            SCI32 = sci32_games()
        if gameid in SCI32:
            return 'gioco SCI32 (640x480, 16 bit), motore non incluso'
    if engine == 'gob' and re.search(r'kFeatures(640x480|640x400|800x600|TrueColor)\b', block):
        return 'versione a 640x480 o a 16 bit'
    if engine == 'lab' and 'GF_LOWRES' not in block:
        return 'versione Windows (640x480)'
    if engine == 'mads' and (gameid == 'nebularbonus' or 'kPlatformMacintosh' in block):
        return 'versione a 640x400/480'
    if engine in ('kyra', 'saga', 'sci') and re.search(r'Common::(JA_JPN|ZH_TWN|ZH_CHN|KO_KOR)\b', block):
        return 'versione giapponese, cinese o coreana (640x400)'
    return None


STR = r'"((?:[^"\\]|\\.)*)"'
FILESPEC = re.compile(
    r'AD_ENTRY1\s*\(\s*' + STR + r'\s*,\s*(?:' + STR + r'|nullptr|0|NULL)\s*\)'
    r'|' + STR + r'\s*,\s*(?:(?:0|[A-Za-z_][A-Za-z_0-9:]*)\s*,\s*)?(?:' + STR + r'|nullptr|NULL)\s*,\s*(-?\d+|AD_NO_SIZE)')
DEFINE = re.compile(r'^[ \t]*#[ \t]*define[ \t]+(\w+)\(([^)]*)\)[ \t]*((?:[^\n]*\\\n)*[^\n]*)', re.M)
GAMESTART = re.compile(r'\{\s*' + STR + r'\s*,\s*(?:' + STR + r'|nullptr|0|NULL)\s*,\s*(?=AD_ENTRY|\{|AD_LISTEND)')
PLATFORM = re.compile(r'Common::kPlatform(\w+)')
TITLE = re.compile(r'\{\s*' + STR + r'\s*,\s*' + STR + r'\s*\}')
IFDEF = re.compile(r'#\s*(?:ifdef\s+ENABLE_(\w+)|if\s+defined\s*\(\s*ENABLE_(\w+)\s*\))')


def read_engine_files(engine):
    d = os.path.join(SRC, 'engines', engine)
    out = []
    for root, dirs, files in os.walk(d):
        for f in sorted(files):
            if f.startswith('detection') or (os.path.basename(root) == 'detection' and f.endswith('.h')):
                out.append(os.path.join(root, f))
    return out


def subengine_spans(text):
    """[(start, end, subengine)] for #ifdef ENABLE_xxx ... #endif blocks (nesting aware)."""
    spans, stack = [], []
    for m in re.finditer(r'#\s*(if|ifdef|ifndef|endif)\b[^\n]*', text):
        kind = m.group(1)
        if kind in ('if', 'ifdef', 'ifndef'):
            mm = IFDEF.match(m.group(0))
            sub = (mm.group(1) or mm.group(2)).lower() if (mm and kind != 'ifndef') else None
            stack.append((m.start(), sub))
        elif stack:
            start, sub = stack.pop()
            if sub:
                spans.append((start, m.end(), sub))
    return spans


def platform_name(p):
    return {'DOS': 'DOS', 'Amiga': 'Amiga', 'Macintosh': 'Mac', 'AtariST': 'Atari',
            'Windows': 'Windows', 'FMTowns': 'FM-Towns', 'PC98': 'PC-98'}.get(p, p)


def split_args(s):
    args, depth, cur, q = [], 0, '', False
    i = 0
    while i < len(s):
        c = s[i]
        if q:
            cur += c
            if c == '\\':
                cur += s[i + 1]; i += 1
            elif c == '"':
                q = False
        elif c == '"':
            q = True; cur += c
        elif c in '({':
            depth += 1; cur += c
        elif c in ')}':
            depth -= 1; cur += c
        elif c == ',' and depth == 0:
            args.append(cur.strip()); cur = ''
        else:
            cur += c
        i += 1
    if cur.strip():
        args.append(cur.strip())
    return args


def expand_macros(text):
    """Expands the function-like macros defined in the file itself (e.g. AGI's GAME_PS, FANMADE)."""
    macros = {}
    for m in DEFINE.finditer(text):
        body = m.group(3).replace('\\\n', ' ')
        macros[m.group(1)] = ([a.strip() for a in m.group(2).split(',') if a.strip()], body)
    text = DEFINE.sub('', text)
    if not macros:
        return text
    call = re.compile(r'\b(' + '|'.join(sorted(macros, key=len, reverse=True)) + r')\s*\(')
    for _ in range(8):
        out, pos, changed = [], 0, False
        for m in call.finditer(text):
            if m.start() < pos:
                continue
            depth, i = 1, m.end()
            while depth and i < len(text):
                ch = text[i]
                if ch == '"':
                    i += 1
                    while i < len(text) and text[i] != '"':
                        i += 2 if text[i] == '\\' else 1
                depth += {'(': 1, ')': -1}.get(text[i], 0) if i < len(text) else 0
                i += 1
            params, body = macros[m.group(1)]
            args = split_args(text[m.end():i - 1])
            for p_, a in zip(params, args):
                body = re.sub(r'\b' + re.escape(p_) + r'\b', lambda _m, a=a: a, body)
            out.append(text[pos:m.start()])
            out.append(body)
            pos, changed = i, True
        out.append(text[pos:])
        text = ''.join(out)
        if not changed:
            break
    return text


def parse_engine(engine):
    entries, titles = [], {}
    for path in read_engine_files(engine):
        text = open(path, encoding='latin-1').read()
        text = re.sub(r'//[^\n]*', '', text)
        text = re.sub(r'/\*.*?\*/', '', text, flags=re.S)
        for m in TITLE.finditer(text):
            gid, title = m.group(1), m.group(2)
            if re.fullmatch(r'[a-z0-9_]+', gid) and (' ' in title or title[:1].isupper()):
                titles.setdefault(gid, title)
        text = expand_macros(text)
        spans = subengine_spans(text)
        starts = list(GAMESTART.finditer(text))
        for k, m in enumerate(starts):
            end = starts[k + 1].start() if k + 1 < len(starts) else len(text)
            block = text[m.start():end]
            files = []
            for f in FILESPEC.finditer(block):
                if f.group(1) is not None:
                    files.append((f.group(1), -1))
                else:
                    size = f.group(5)
                    files.append((f.group(3), int(size) if size.lstrip('-').isdigit() else -1))
            if not files:
                continue
            p = PLATFORM.search(block)
            sub = next((s for a, b, s in spans if a <= m.start() < b), None)
            entries.append(dict(engine=engine, gameid=m.group(1), files=files,
                                platform=p.group(1) if p else 'DOS', demo='ADGF_DEMO' in block, sub=sub,
                                variant_reason=entry_reason(engine, m.group(1), block)))
    return entries, titles


def main():
    exe_of = {}
    for line in open(GROUPS):
        parts = line.split(None, 5)	# dir, executable, floppy set, engines, data files, description
        if len(parts) >= 4 and not parts[0].startswith('#'):
            for e in parts[3].split(','):
                exe_of.setdefault(e, parts[1])
    # SCUMM has its own detection (index files), handled by the converter
    engines = sorted((set(exe_of) | set(UNSUPPORTED)) - {'scumm', 'scumm_7_8'})
    rows, files_out, titles_all = [], [], {}
    for e in engines:
        if not os.path.isdir(os.path.join(SRC, 'engines', e)):
            continue
        entries, titles = parse_engine(e)
        titles_all.update({(e, g): t for g, t in titles.items()})
        for ent in entries:
            reason = (UNSUPPORTED.get(e) or UNSUPPORTED.get(ent['sub'] or '') or UNSUPPORTED_GAMES.get((e, ent['gameid']))
                      or ent['variant_reason'])
            if not reason and e not in exe_of:
                continue
            first = len(files_out)
            seen = set()
            for name, size in ent['files']:
                key = name.lower()
                if key in seen:
                    continue
                seen.add(key)
                files_out.append((key, size))
            rows.append((e, ent['gameid'], titles.get(ent['gameid'], ent['gameid']), platform_name(ent['platform']),
                         ent['demo'], reason or '', exe_of.get(e, '') if not reason else '', first, len(files_out) - first))

    def c(s):
        return '"' + s.replace('\\', '\\\\').replace('"', '\\"') + '"'

    with open(OUT, 'w', encoding='utf-8') as o:
        o.write('// Generated by convertitore/tools/gen_gamedb.py from ScummVM 2026.4.0 detection tables. Do not edit.\n')
        o.write('static const GameDbFile kGameDbFiles[] = {\n')
        for name, size in files_out:
            o.write('\t{%s, %d},\n' % (c(name), size))
        o.write('};\n\nstatic const GameDbEntry kGameDb[] = {\n')
        for e, gid, title, plat, demo, reason, exe, first, n in rows:
            o.write('\t{%s, %s, %s, %s, %s, %s, %s, %d, %d},\n' % (c(e), c(gid), c(title), c(plat), 'true' if demo else 'false',
                                                                 c(reason), c(exe), first, n))
        o.write('};\n\nstatic const GameDbEngine kGameDbEngines[] = {\n')
        for e in sorted(exe_of):
            o.write('\t{%s, %s},\n' % (c(e), c(exe_of[e])))
        o.write('};\n')
    per = {}
    for r in rows:
        per[r[0]] = per.get(r[0], 0) + 1
    print('%d variants, %d files: %s' % (len(rows), len(files_out), ' '.join('%s=%d' % kv for kv in sorted(per.items()))))


main()
