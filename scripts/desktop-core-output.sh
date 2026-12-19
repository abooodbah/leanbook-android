#!/bin/sh
# Writes native-tests/desktop-core-output.txt: what the desktop core gives
# the reader for every book tests/fixtures/make_books.py makes, built from a
# checkout of the desktop repository itself, not from this app's copy.
#
#   scripts/desktop-core-output.sh /path/to/leanbook
#
# Run it with the same desktop commit as scripts/update-core.sh. CI compares
# the core built for Android (CoreOutputTest, on the emulator) and this
# app's copy built for the runner with the file this writes.
set -eu

desktop=${1:?usage: scripts/desktop-core-output.sh /path/to/leanbook}
desktop=$(cd "$desktop" && pwd)
here=$(cd "$(dirname "$0")/.." && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

mkdir -p "$work/source"
ln -s "$desktop/src/core" "$work/source/core"
ln -s "$desktop/third_party/miniz" "$work/source/miniz"
ln -s "$desktop/third_party/pugixml" "$work/source/pugixml"
cmake -S "$here/native-tests" -B "$work/build" -DCMAKE_BUILD_TYPE=Release \
  -DLEANBOOK_SOURCE="$work/source" >/dev/null
cmake --build "$work/build" --target book-dump --parallel >/dev/null
python3 "$desktop/tests/fixtures/make_books.py" "$work/books" >/dev/null
"$work/build/book-dump" "$work/books" "$desktop/tests/fixtures/find-cases.txt" \
  "$here/native-tests/book-dump-queries.txt" > "$here/native-tests/desktop-core-output.txt"
echo "Wrote native-tests/desktop-core-output.txt from desktop commit $(git -C "$desktop" rev-parse HEAD 2>/dev/null || echo "${DESKTOP_COMMIT:-unknown}")"
