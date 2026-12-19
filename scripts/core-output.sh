#!/bin/sh
# Builds this app's copy of the core for the machine it runs on, writes the
# desktop's test books, and checks that book-dump writes exactly
# native-tests/desktop-core-output.txt (written from the desktop repository
# itself by scripts/desktop-core-output.sh). Also runs the desktop's own
# core and host-rule tests on the copy.
set -eu

here=$(cd "$(dirname "$0")/.." && pwd)
build="$here/build/native-tests"
cmake -S "$here/native-tests" -B "$build" -DCMAKE_BUILD_TYPE=Release
cmake --build "$build" --parallel
ctest --test-dir "$build" --output-on-failure
rm -rf "$build/dump-books"
python3 "$here/native-tests/desktop/fixtures/make_books.py" "$build/dump-books" >/dev/null
"$build/book-dump" "$build/dump-books" "$here/native-tests/desktop/fixtures/find-cases.txt" \
  "$here/native-tests/book-dump-queries.txt" > "$build/core-output.txt"
if diff -u "$here/native-tests/desktop-core-output.txt" "$build/core-output.txt"; then
  echo "The copy of the core writes the desktop core's output for $(grep -c '^book ' "$build/core-output.txt") books."
else
  echo "The copy of the core does not write the desktop core's output."
  exit 1
fi
