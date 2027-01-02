#!/usr/bin/env python3
"""Check CMake source lists, regenerate string catalogs and test both importers."""
import argparse
from pathlib import Path
import subprocess
import sys


ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check-clean', action='store_true',
                        help='Fail if the Git working tree is not clean after generation (CI).')
    args = parser.parse_args()

    for script in (
        'app-cross/ci/check-cmake-files.py',
        'app-android/scripts/import-apple-strings.py',
        'app-cross/wx/scripts/import-apple-strings.py',
        'app-android/tests/string_generation.py',
        'app-cross/wx/tests/string_generation.py',
    ):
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
