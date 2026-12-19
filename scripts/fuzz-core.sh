#!/bin/sh
# Runs the desktop's libFuzzer harness (native-tests/desktop/core/FuzzOpen.cpp)
# on this app's copy of the core, with address and undefined-behaviour
# sanitizers, for SECONDS seconds (default 300). The seed corpus is the
# desktop's test books, except the 30 MB picture book. Needs Clang.
#
#   scripts/fuzz-core.sh [SECONDS]
set -eu

seconds=${1:-300}
here=$(cd "$(dirname "$0")/.." && pwd)
build="$here/build/fuzz"
CC=clang CXX=clang++ cmake -S "$here/native-tests" -B "$build" -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DLEANBOOK_ENABLE_FUZZ=ON >/dev/null
cmake --build "$build" --target leanbook_fuzz_open --parallel >/dev/null
rm -rf "$build/seeds" "$build/corpus"
mkdir -p "$build/corpus"
python3 "$here/native-tests/desktop/fixtures/make_books.py" "$build/seeds" >/dev/null
rm -f "$build/seeds/image-heavy.epub"
"$build/leanbook_fuzz_open" "$build/corpus" "$build/seeds" -max_total_time="$seconds" \
  -rss_limit_mb=2048 -max_len=1048576 -print_final_stats=1
