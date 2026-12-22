#!/usr/bin/env python3
"""Verify explicit CMake source lists against the files tracked by Git."""
from collections import Counter
from pathlib import Path
import re
import subprocess
import sys


ROOT = Path(__file__).resolve().parents[1]


def main():
    tracked = subprocess.check_output(
        ['git', 'ls-files', '-z', '--', 'src/app', 'src/shared', 'src/models'],
        cwd=ROOT, text=True,
    ).split('\0')
    expected = Counter(path for path in tracked if path.endswith('.cc'))
    cmake = (ROOT / 'cmake/files.cmake').read_text(encoding='utf-8')
    cmake = cmake.replace('${PASSEPARTOUT_SRC}/', 'src/')
    listed = Counter(re.findall(r'^\s*"?([\w./+\-]+\.cc)"?\s*$', cmake, re.MULTILINE))
    for path in sorted(expected - listed):
        print(f'Missing from cmake/files.cmake: {path}', file=sys.stderr)
    for path in sorted(listed - expected):
        print(f'Unknown or duplicate entry in cmake/files.cmake: {path}', file=sys.stderr)
    return int(expected != listed)


if __name__ == '__main__':
    sys.exit(main())
