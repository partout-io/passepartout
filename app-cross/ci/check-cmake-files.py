#!/usr/bin/env python3
"""Check maintained C++ filenames and explicit CMake source lists."""
from collections import Counter
from pathlib import Path
import re
import subprocess
import sys


ROOT = Path(__file__).resolve().parents[1]
CPP_SUFFIX = re.compile(r'\.(?:cc|cpp|h|hpp)(?:\.in)?$')
CPP_NAME = re.compile(r'[A-Z][a-zA-Z0-9]*(?:\+[A-Z][a-zA-Z0-9]*)?')


def main():
    paths = subprocess.check_output(
        ['git', 'ls-files', '-z', '--cached', '--others', '--exclude-standard',
         '--', 'src', 'tests', 'wx/src', 'wx/tests'],
        cwd=ROOT, text=True,
    ).rstrip('\0').split('\0')
    paths = [path for path in paths if (ROOT / path).is_file()]
    invalid_names = False
    for path in paths:
        # Generated model names belong to the shared code generator.
        if path.startswith('wx/src/models/'):
            continue
        name = Path(path).name
        suffix = CPP_SUFFIX.search(name)
        if suffix and not CPP_NAME.fullmatch(name[:suffix.start()]):
            print(f'Use UpperCamelCase (optionally Type+Domain) for C++ filenames: {path}', file=sys.stderr)
            invalid_names = True

    expected = Counter(path for path in paths
                       if path.startswith('wx/src/') and path.endswith('.cc'))
    cmake = (ROOT / 'wx/cmake/files.cmake').read_text(encoding='utf-8')
    listed = Counter("wx/" + path for path in re.findall(r'^\s*"?([\w./+\-]+\.cc)"?\s*$', cmake, re.MULTILINE))
    for path in sorted(expected - listed):
        print(f'Missing from wx/cmake/files.cmake: {path}', file=sys.stderr)
    for path in sorted(listed - expected):
        print(f'Unknown or duplicate entry in wx/cmake/files.cmake: {path}', file=sys.stderr)
    return int(invalid_names or expected != listed)


if __name__ == '__main__':
    sys.exit(main())
