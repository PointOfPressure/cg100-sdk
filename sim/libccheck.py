#!/usr/bin/env python3
# sim/libccheck.py <calc-libc.txt> <add-in objects...> -- <the simulator's own objects...>
# The simulator links against the PC's C library, which has far more than the calculator's
# (fxlibc + OpenLibm). This lists the C functions the add-in calls that the calculator lacks,
# so the sim fails where the calculator's link would. Exit 1 if any.
import re, subprocess, sys

# On the calculator but not for add-ins (gint's BFile file calls: use cg.h's file_* instead)
NOT_FOR_ADDINS = {n: "gint's file calls aren't for the CG100: use file_read()/file_write() (cg.h)"
                  for n in ('fopen', 'freopen', 'fdopen', 'remove', 'rename', 'open', 'creat',
                            'unlink', 'mkdir', 'rmdir', 'opendir', 'stat', 'lseek')}
NOT_FOR_ADDINS.update({n: 'there is no console: read keys with key_wait() (cg.h)'
                       for n in ('scanf', 'getchar', 'gets', 'vscanf')})
HINTS = {
    'bsearch': 'write the binary search as a loop',
    'strtok_r': 'use strtok(), or walk the string with strchr()',
    'strlcpy': 'use snprintf(dst, size, "%s", src)',
    'strlcat': 'use snprintf(dst + strlen(dst), size - strlen(dst), "%s", src)',
    'strsep': 'use strtok(), or walk the string with strchr()',
    'itoa': 'use snprintf(buf, sizeof buf, "%d", n)',
    'getenv': 'there is no environment',
    'system': 'there is no shell',
    'sleep': 'use cg_sleep_ms() (cg.h)',
    'usleep': 'use cg_sleep_ms() (cg.h)',
    'nanosleep': 'use cg_sleep_ms() (cg.h)',
    'exp10': 'use pow(10, x)',
    'pow10': 'use pow(10, x)',
    'random': 'use rand(), or your own generator (examples/snake)',
    'srandom': 'use srand()',
    'drand48': 'use rand() / (RAND_MAX + 1.0)',
    'gettimeofday': 'use cg_ms() (cg.h)',
    'clock_gettime': 'use cg_ms() (cg.h)',
    'strerror_r': 'use strerror()',
    'isascii': 'use (c >= 0 && c < 128)',
}
IGNORE = re.compile(r'^(__asan|__ubsan|__sanitizer|__lsan|_GLOBAL_OFFSET_TABLE_|__stack_chk_fail|__dso_handle|__gmon_start__|__fdelt_chk)')
GLIBC_ALIAS = {   # names glibc's headers turn standard calls into
    '__ctype_b_loc': 'isalpha', '__ctype_tolower_loc': 'tolower', '__ctype_toupper_loc': 'toupper',
    '__errno_location': 'errno', '__assert_fail': 'assert', '_setjmp': 'setjmp', '__sigsetjmp': 'setjmp',
    '__strdup': 'strdup', '__strndup': 'strndup',
}


def syms(objs, flag):
    if not objs:
        return set()
    out = subprocess.run(['nm', flag] + objs, capture_output=True, text=True).stdout
    return {l.split()[-1] for l in out.splitlines() if l.strip() and not l.endswith(':') and len(l.split()) >= 2}


def main():
    calc = {l.strip() for l in open(sys.argv[1]) if l.strip() and not l.startswith('#')} | {'assert'}
    args = sys.argv[2:]
    cut = args.index('--')
    addin, ours = args[:cut], args[cut + 1:]
    defined = syms(addin + ours, '--defined-only')
    bad = []
    for u in sorted(syms(addin, '-u')):
        if IGNORE.match(u) or u in defined:
            continue
        base = GLIBC_ALIAS.get(u, u)
        base = re.sub(r'^__isoc(99|23)_', '', base)
        base = re.sub(r'^__(\w+)_chk$', r'\1', base)
        if base in NOT_FOR_ADDINS:
            bad.append('%s(): %s.' % (base, NOT_FOR_ADDINS[base]))
        elif base not in calc:
            hint = HINTS.get(base)
            bad.append("%s() isn't in the calculator's C library (fxlibc)%s." % (base, ': ' + hint if hint else ''))
    for b in bad:
        print('Not on the calculator: ' + b)
    if bad:
        print("The calculator has the C library listed in llms-full.txt section 8 (all of it: sim/calc-libc.txt).")
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
