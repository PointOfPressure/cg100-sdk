#!/usr/bin/env python3
"""check.sh's work: build an add-in's .g3a and check it against the CG100's
rules, then run it in the simulator under the sanitizers.

    tools/check.py <addin> [--strict] [--no-build] [--keys "..."]

Each problem is one FAIL (a rule the calculator enforces by freezing,
resetting or refusing the add-in) or WARN (likely wrong) line with a fix.
Exit 1 when anything FAILs (with --strict, WARNs too)."""
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# Static data: gint's static RAM is 512 KiB - 5 KiB VBR - 16 KiB stack reserve
# = 502,784 B, and gint takes about 182 KB of it before main() (its VRAM).
# cgdoom-cg100 keeps 192 KiB free for that; so do we.
STATIC_LIMIT = 502784 - 192 * 1024
BINARY_LIMIT = 2 * 1024 * 1024
FRAME_LIMIT = 4096      # bytes of locals in one function (the stack's free depth is unknown)

FORBIDDEN = {
    'getkey': "gint's getkey() hands control to the OS and has wrong key names on the CG100. Use key_wait() or keys_update() + key_pressed(K_...).",
    'getkey_opt': "Use key_wait() or keys_update() + key_pressed(K_...).",
    'keydown': "gint's keydown() uses wrong key names on the CG100. Use keys_update() then key_down(K_...).",
    'keydown_all': "Use keys_update() then key_down(K_...).",
    'keydown_any': "Use keys_update() then key_any_down().",
    'pollevent': "Use keys_update() and key_pressed(K_...).",
    'waitevent': "Use key_wait().",
    'clearevents': "Use keys_update() once per frame.",
    'gint_osmenu': "Freezes the CG100. Quit with cg_quit(); return 0; from main().",
    'gint_poweroff': "Use cg_power_off() from power.h.",
    'gint_set_quit_handler': "Quit by returning from main().",
}

fails, warns = [], []


def fail(what, fix):
    fails.append((what, fix))
    print('FAIL  %s\n      fix: %s' % (what, fix))


def warn(what, fix):
    warns.append((what, fix))
    print('WARN  %s\n      fix: %s' % (what, fix))


def strip_code(src):
    """Comments and string contents blanked (newlines kept, so line numbers hold)."""
    out = []
    i, n = 0, len(src)
    while i < n:
        c = src[i]
        if src.startswith('//', i):
            j = src.find('\n', i)
            j = n if j < 0 else j
            out.append(' ' * (j - i))
            i = j
        elif src.startswith('/*', i):
            j = src.find('*/', i + 2)
            j = n if j < 0 else j + 2
            out.append(re.sub(r'[^\n]', ' ', src[i:j]))
            i = j
        elif c in '"\'':
            j = i + 1
            while j < n and src[j] != c:
                j += 2 if src[j] == '\\' else 1
            out.append(c + re.sub(r'[^\n]', ' ', src[i + 1:j]) + c)
            i = j + 1
        else:
            out.append(c)
            i += 1
    return ''.join(out)


def line_of(src, pos):
    return src.count('\n', 0, pos) + 1


def cmake_info(addin):
    cm = open(os.path.join(addin, 'CMakeLists.txt')).read()

    def one(key):
        m = re.search(key + r'\s+"?([^"\s)]+)"?', cm)
        return m.group(1) if m else None
    m = re.search(r'SOURCES\s+(.*?)(?:\s+(?:ASSETS|ICON_UNS|ICON_SEL|NAME|FILE|TARGET)\b|\))', cm, re.S)
    srcs = [s for s in (m.group(1).split() if m else []) if s.endswith('.c')]
    return {'target': one('TARGET'), 'file': one('FILE'), 'name': one('NAME'),
            'icon_uns': one('ICON_UNS'), 'icon_sel': one('ICON_SEL'), 'sources': srcs}


def loops_with(code, pos_list):
    """Bodies of while/for/do loops: (start, end) spans."""
    spans = []
    for m in re.finditer(r'\b(while|for|do)\b', code):
        i = m.end()
        if m.group(1) != 'do':
            # skip the (...) header
            while i < len(code) and code[i] in ' \t\n':
                i += 1
            if i >= len(code) or code[i] != '(':
                continue
            depth = 0
            while i < len(code):
                if code[i] == '(':
                    depth += 1
                elif code[i] == ')':
                    depth -= 1
                    if depth == 0:
                        break
                i += 1
            i += 1
        while i < len(code) and code[i] in ' \t\n':
            i += 1
        if i >= len(code) or code[i] != '{':
            continue
        depth, j = 0, i
        while j < len(code):
            if code[j] == '{':
                depth += 1
            elif code[j] == '}':
                depth -= 1
                if depth == 0:
                    break
            j += 1
        spans.append((i, j))
    return spans


# What fxlibc's printf does differently (checked in the emulator; sim.c's fmt_check is the same list)
FMT_RE = re.compile(r"%([-+ #0']*)(\*|\d*)(?:\.(\*|\d*))?(hh|h|ll|l|z|j|t|L|q)?([A-Za-z%]?)")
STAR_FIX = ('Copy the part you want into a buffer with memcpy and print that with %s, '
            'or use a fixed width (%5d).')


def fmt_problem(s):
    for m in FMT_RE.finditer(s):
        flags, width, prec, size, conv = m.groups()
        if conv == '%':
            continue
        if width == '*' or prec == '*':
            return ('uses *', "The calculator's printf has no * width/precision (\"%.*s\" prints garbage). " + STAR_FIX)
        if ' ' in flags and conv in ('a', 'A', 's', 'c'):
            continue    # "50% as good": prose more likely than a format
        if conv in ('a', 'A'):
            return ('uses %a', "The calculator's printf prints nothing for %a. Use %g or %e.")
        if conv == 's' and prec is not None and (prec == '' or int(prec) == 0):
            return ('uses %.0s', "The calculator's printf prints the whole string for %.0s. Leave the %s out instead.")
        if conv in ('g', 'G') and '#' in flags:
            return ('uses %#g', "The calculator's printf drops trailing zeros even with #. Use %.Nf for fixed decimals.")
        if conv in ('c', 's') and size in ('l', 'L'):
            return ('uses %lc/%ls', 'Wide characters differ on the calculator: write UTF-8 in a char string, print with %s.')
    return None


def source_checks(addin, info):
    main_files = []
    for rel in info['sources']:
        path = os.path.join(addin, rel)
        raw = open(path, encoding='utf-8', errors='replace').read()
        code = strip_code(raw)
        for m in re.finditer(r'\b(' + '|'.join(FORBIDDEN) + r')\s*\(', code):
            fail('%s:%d calls %s()' % (rel, line_of(code, m.start()), m.group(1)), FORBIDDEN[m.group(1)])
        for m in re.finditer(r'#\s*include\s*<gint/(keyboard|keycodes|getkey)\.h>', raw):
            fail('%s:%d includes <gint/%s.h>' % (rel, line_of(raw, m.start()), m.group(1)),
                 'Remove it: keys come from cg.h (keys_update, key_pressed(K_EXE), key_wait).')
        for m in re.finditer(r'\bKEY_[A-Z0-9_]+\b', code):
            if m.group(0) in ('KEY_REPEAT_FIRST_MS', 'KEY_REPEAT_NEXT_MS', 'KEY_STALL_MS'):
                continue
            fail('%s:%d uses gint key name %s' % (rel, line_of(code, m.start()), m.group(0)),
                 "gint's key names are wrong for the CG100: use cg.h's K_ names (K_EXE, K_UP, K_7...).")
            break
        # printf formats the calculator's printf (fxlibc) prints differently
        for m in re.finditer(r'"((?:[^"\\\n]|\\.)*)"', raw):
            s = m.group(1)
            bad = fmt_problem(s) if '%' in s else None
            if bad and not strip_code(raw[:m.start()]).rstrip().endswith('//'):
                if code[m.start():m.start() + 1] == '"':
                    fail('%s:%d printf format "%s" %s' % (rel, line_of(raw, m.start()), s, bad[0]), bad[1])
        if re.search(r'\bint\s+main\s*\(', code):
            main_files.append(rel)
            if not re.search(r'\bcg_init\s*\(', code):
                fail('%s: main() never calls cg_init()' % rel,
                     'Start main() with:  if(!cg_init()) return 1;')
            if not re.search(r'\bcg_quit\s*\(', code):
                fail('%s: main() never calls cg_quit()' % rel, 'End main() with:  cg_quit(); return 0;')
        # file calls in a loop that draws frames
        for a, b in loops_with(code, None):
            body = code[a:b]
            if 'dupdate' not in body:
                continue
            for m in re.finditer(r'\b(file_read|file_write|file_read_part|file_write_part|file_size|file_delete|file_list|save_read|save_write)\s*\(', body):
                warn('%s:%d %s() inside a loop that draws frames' % (rel, line_of(code, a + m.start()), m.group(1)),
                     'File calls take tens of ms each and hand over to the OS: make sure it runs once '
                     '(on a key, at game over), not every frame.')
                break
    if not main_files:
        fail('no int main(void) in SOURCES', 'The add-in starts at main(): int main(void) { if(!cg_init()) return 1; ... }')


def find_toolchain():
    """(folder, None) or (None, where it looked): tools/toolchain.sh decides."""
    p = subprocess.run([os.path.join(ROOT, 'tools', 'toolchain.sh')], capture_output=True, text=True)
    if p.returncode == 0:
        return p.stdout.strip(), None
    return None, p.stderr.strip()


def build_checks(addin, info):
    tc, why = find_toolchain()
    if not tc:
        fail('no calculator toolchain, so no .g3a was built: ' + why,
             'Run tools/get-toolchain.sh (Linux x86_64). If you put it somewhere else: '
             'export CG100_TOOLCHAIN=<that folder>. No Linux: CI (README: "No Linux?"). Sim checks still ran.')
        return None
    p = subprocess.run([os.path.join(ROOT, 'build.sh'), addin], capture_output=True, text=True)
    log = p.stdout + p.stderr
    os.makedirs(os.path.join(addin, 'build-cg'), exist_ok=True)
    open(os.path.join(addin, 'build-cg', 'check-build.log'), 'w').write(log)
    if p.returncode != 0:
        errs = [l for l in log.splitlines() if 'error' in l.lower()][:12]
        for l in errs:
            print('      ' + l)
        fail('the .g3a did not build', 'Fix the errors above (full log: %s/build-cg/check-build.log).' % os.path.basename(addin))
        return None
    seen = set()
    for l in log.splitlines():
        if 'warning:' in l and l not in seen:
            seen.add(l)
            short = l.replace(addin + '/', '')
            fail('compiler warning: ' + short, 'Fix it: warnings in C are often real bugs on the calculator.')
    elf = os.path.join(addin, 'build-cg', info['target'])
    bin_tools = os.path.join(tc, 'bin')
    out = subprocess.run([os.path.join(bin_tools, 'sh-elf-readelf'), '-S', '-W', elf], capture_output=True, text=True).stdout
    sizes = {}
    for m in re.finditer(r'\]\s+(\S+)\s+\S+\s+[0-9a-f]+\s+[0-9a-f]+\s+([0-9a-f]+)', out):
        sizes[m.group(1)] = int(m.group(2), 16)
    static = sum(sizes.get(s, 0) for s in ('.data', '.data.4', '.bss', '.gint.bss'))
    result = {'static': static}
    if static > STATIC_LIMIT:
        nm = subprocess.run([os.path.join(bin_tools, 'sh-elf-nm'), '-S', '--size-sort', '-r', elf], capture_output=True, text=True).stdout
        big = [l.split() for l in nm.splitlines() if len(l.split()) == 4 and l.split()[2] in 'bBdD']
        top = ', '.join('%s %d B' % (b[3].lstrip('_'), int(b[1], 16)) for b in big[:4])
        fail('static data (.data + .bss) is %d B, over the %d B budget' % (static, STATIC_LIMIT),
             'Big global/static arrays share gint\'s 512 KiB with its VRAM. malloc them in main() instead. Biggest: ' + top)
    nm = subprocess.run([os.path.join(bin_tools, 'sh-elf-nm'), elf], capture_output=True, text=True).stdout
    defined = set(l.split()[-1] for l in nm.splitlines() if re.match(r'^[0-9a-f]+ T ', l))
    for f in FORBIDDEN:
        if '_' + f in defined:
            fail('the .g3a links %s()' % f, FORBIDDEN[f])
    binp = os.path.join(addin, 'build-cg', info['target'] + '.bin')
    if os.path.exists(binp) and os.path.getsize(binp) > BINARY_LIMIT:
        fail('binary is %d B, over 2 MiB' % os.path.getsize(binp), 'Shrink images (smaller, fewer colours) or code.')
    g3a = os.path.join(addin, info['file'] or '')
    if os.path.exists(g3a):
        result['g3a'] = g3a
        result['g3a_size'] = os.path.getsize(g3a)
        if result['g3a_size'] > BINARY_LIMIT + 0x10000:
            fail('%s is %d B, over 2 MiB' % (info['file'], result['g3a_size']), 'Shrink images or code.')
    # stack frames
    for dp, dn, fn in os.walk(os.path.join(addin, 'build-cg')):
        for f in fn:
            if not f.endswith('.su') or '/lib/' in dp.replace(os.sep, '/') + '/':
                continue
            for l in open(os.path.join(dp, f)):
                parts = l.rstrip('\n').split('\t')
                if len(parts) >= 2 and parts[1].isdigit() and int(parts[1]) > FRAME_LIMIT:
                    where = parts[0].replace(addin + '/', '')
                    fail('%s uses %s B of stack' % (where, parts[1]),
                         'The stack is small and its size unknown: keep big arrays off it. Make them static (small ones) or malloc them.')
    return result


def icon_checks(addin, info):
    try:
        from PIL import Image
    except ImportError:
        warn('Pillow is not installed, icons not checked', 'pip install pillow (or apt install python3-pil)')
        return
    for key in ('icon_uns', 'icon_sel'):
        rel = info[key]
        if not rel:
            fail('no %s in CMakeLists.txt' % key.upper(), 'Add ICON_UNS assets/icon-uns.png ICON_SEL assets/icon-sel.png')
            continue
        p = os.path.join(addin, rel)
        if not os.path.exists(p):
            fail('icon %s is missing' % rel, 'Copy one from hello/assets/ (92 x 64 PNG).')
            continue
        size = Image.open(p).size
        if size != (92, 64):
            fail('icon %s is %d x %d' % (rel, size[0], size[1]), 'Icons must be 92 x 64 pixels.')


def name_checks(info):
    f = info['file'] or ''
    if not re.match(r'^[A-Za-z0-9]{1,8}\.g3a$', f):
        fail('FILE "%s" is not a CG100 file name' % f, 'Use 1-8 letters or digits plus .g3a, e.g. "Snake.g3a".')


def sim_checks(addin, keys, strict):
    out = os.path.join(addin, 'build-sim', 'check')
    args = [os.path.join(ROOT, 'sim.sh'), addin, '--out', out]
    default_keys = 'wait:500 UP DOWN LEFT RIGHT OK EXE wait:500 BACK wait:300 BACK wait:300 AC wait:300 BACK'
    if keys:
        args += ['--keys', keys]
    elif not os.path.exists(os.path.join(addin, 'test', 'keys.txt')):
        args += ['--keys', default_keys]
    p = subprocess.run(args, capture_output=True, text=True)
    txt = p.stdout + p.stderr
    rc = p.returncode
    tail = '\n'.join('      ' + l for l in txt.strip().splitlines()[-12:])
    if rc == 6:
        print(tail)
        fail('the add-in did not build for the simulator', 'Fix the errors above.')
        return None
    if rc == 1:
        rep = [l for l in txt.splitlines() if 'runtime error' in l or 'ERROR: AddressSanitizer' in l or re.search(r'#[0-3] .* in \S+ /', l)]
        for l in rep[:6]:
            print('      ' + l.strip())
        fail('the add-in crashed in the simulator',
             'The lines above name the file and line (first "in ... yourfile.c:LINE"). On the calculator this crashes or corrupts memory.')
    if rc == 3:
        fail('the add-in got stuck in the simulator', 'Every loop must call keys_update()/key_wait() or cg_sleep_ms(), and dupdate() to show anything.')
    if rc == 4:
        fail('a printf format the calculator prints differently reached at run time',
             "The sim's message above says which and what to use instead.")
    for l in txt.splitlines():
        if l.startswith('WARNING: '):
            msg = l[9:]
            if 'file calls in 10 frames' in msg:
                fail('sim: ' + msg.split(':')[0], 'Read files at start; write when something changes, not every frame.')
            elif 'cg_init() was never called' in msg or 'cg_quit()' in msg:
                fail('sim: ' + msg, 'main(): if(!cg_init()) return 1; ... cg_quit(); return 0;')
            else:
                warn('sim: ' + msg, 'Look at the pictures in %s/ to see it.' % os.path.relpath(out))
    log = open(os.path.join(out, 'log.txt')).read() if os.path.exists(os.path.join(out, 'log.txt')) else ''
    if 'end: still running when the script ended' in log:
        warn('the add-in did not quit at the end of the key script',
             'Make BACK (or AC) leave the add-in, as every CG100 add-in does; or end test/keys.txt with the keys that quit.')
    ref = os.path.join(addin, 'test', 'final.png')
    fin = os.path.join(out, 'final.png')
    if os.path.exists(ref) and os.path.exists(fin) and rc in (0, 2):
        try:
            from PIL import Image
            a = list(Image.open(ref).convert('RGB').getdata())
            b = list(Image.open(fin).convert('RGB').getdata())
            diff = sum(1 for x, y in zip(a, b) if x != y)
            if diff:
                (fail if strict else warn)('the final screen differs from test/final.png in %d pixels' % diff,
                     'Look at both. If the new one is right: cp %s %s' % (os.path.relpath(fin), os.path.relpath(ref)))
        except ImportError:
            pass
    return out


def main():
    a = sys.argv[1:]
    if not a or a[0].startswith('-'):
        print(__doc__)
        return 2
    addin = os.path.abspath(a[0])
    strict = '--strict' in a
    keys = a[a.index('--keys') + 1] if '--keys' in a else None
    if not os.path.exists(os.path.join(addin, 'CMakeLists.txt')):
        print('%s/CMakeLists.txt not found: give the add-in\'s folder' % a[0])
        return 2
    info = cmake_info(addin)
    name_checks(info)
    source_checks(addin, info)
    icon_checks(addin, info)
    res = None if '--no-build' in a else build_checks(addin, info)
    out = sim_checks(addin, keys, strict)
    print()
    if res and 'g3a' in res:
        print('built  %s  %d B; static data %d of %d B' % (os.path.relpath(res['g3a']), res['g3a_size'], res['static'], STATIC_LIMIT))
    if out:
        print('sim    pictures and log.txt in %s/ (simulated only, not a calculator test)' % os.path.relpath(out))
    bad = len(fails) + (len(warns) if strict else 0)
    print('check: %s' % ('OK' + (' with %d warning(s)' % len(warns) if warns else '') if not bad
                         else '%d problem(s)%s' % (len(fails), ', %d warning(s)' % len(warns) if warns else '')))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
