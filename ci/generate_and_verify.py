#!/usr/bin/env python3
"""Regenerate and test Android translations, optionally including wxWidgets checks."""
import argparse
from pathlib import Path
import subprocess
import sys


ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check-clean', action='store_true',
                        help='Fail if the Git working tree is not clean after generation (CI).')
    parser.add_argument('--include-wx', action='store_true', help='Include the wxWidgets source and translation checks.')
    args = parser.parse_args()

    scripts = [
        'app-android/scripts/import-apple-strings.py',
        'app-android/tests/string_generation.py',
    ]
    if args.include_wx:
        scripts.extend([
            'app-cross/ci/check-cmake-files.py',
            'app-cross/wx/scripts/import-apple-strings.py',
            'app-cross/wx/tests/string_generation.py',
        ])
    for script in scripts:
        print(f'Running {script}', flush=True)
        result = subprocess.run([sys.executable, '-B', script], cwd=ROOT)
        if result.returncode:
            return result.returncode

    if args.check_clean:
        status = subprocess.check_output(['git', 'status', '--porcelain'], cwd=ROOT)
        if status:
            print('Working tree is not clean after generation:', file=sys.stderr)
            sys.stderr.buffer.write(status)
            return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
