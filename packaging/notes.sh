#!/bin/sh
# notes.sh VERSION: the text of a release: what CHANGELOG.md says about that version, and which file is for whom.
set -e
cd "$(dirname "$0")/.."
changes=$(awk -v version="$1" '/^## /{on = $2 == version; next} on' CHANGELOG.md)
[ -n "$changes" ] || { echo "CHANGELOG.md says nothing about $1" >&2; exit 1; }
printf "## What is new\n%s\n\nEarlier versions: [CHANGELOG.md](https://github.com/Torisutan/hwmr-sdl/blob/main/CHANGELOG.md)\n\n## Download\n\n" "$changes"
cat packaging/notes.md
