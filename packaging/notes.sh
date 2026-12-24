#!/bin/sh
# notes.sh VERSION: the text of a release: what CHANGELOG.md says about that version, and which file is for whom.
set -e
cd "$(dirname "$0")/.."
changes=$(awk -v version="$1" '/^## /{on = $2 == version; next} on' CHANGELOG.md)
[ -n "$changes" ] || { echo "CHANGELOG.md says nothing about $1" >&2; exit 1; }
printf "## Changes\n%s\n\n[Older versions](https://github.com/Torisutan/hwmr-sdl/blob/main/CHANGELOG.md)\n\n## Downloads\n\n" "$changes"
cat packaging/notes.md
