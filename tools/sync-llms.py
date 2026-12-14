#!/usr/bin/env python3
"""Fill llms-full.txt's FILE blocks from the files they name, so the example in
it is always the code in the repository.   tools/sync-llms.py [--check]
With --check: exit 1 if llms-full.txt is out of date (and change nothing)."""
import os
import re
import sys

root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
path = os.path.join(root, 'llms-full.txt')
old = open(path).read()


def fill(m):
    name = m.group(1)
    body = open(os.path.join(root, name)).read()
    if not body.endswith('\n'):
        body += '\n'
    return '=== FILE: %s ===\n%s=== END FILE ===' % (name, body)


new = re.sub(r'=== FILE: (\S+) ===\n.*?=== END FILE ===', fill, old, flags=re.S)
if '--check' in sys.argv:
    if new != old:
        print('llms-full.txt is out of date: run tools/sync-llms.py')
        sys.exit(1)
    sys.exit(0)
if new != old:
    open(path, 'w').write(new)
    print('llms-full.txt updated')
