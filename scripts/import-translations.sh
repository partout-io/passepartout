#!/bin/bash
set -e

script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
"$script_dir/../app-apple/scripts/import-translations-txts.sh"
python3 "$script_dir/../app-android/scripts/import-apple-strings.py"
python3 "$script_dir/../app-cross/wx/scripts/import-apple-strings.py"
