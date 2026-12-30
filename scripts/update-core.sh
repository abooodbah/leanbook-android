#!/bin/sh
# Copies the desktop LeanBook files this app uses from a checkout of the
# desktop repository, then rewrites third_party/desktop-files.sha256.
#
#   scripts/update-core.sh /path/to/leanbook
#
# Run it on a checkout of a desktop release tag (or the commit named in
# docs/ORIGIN.md), never on desktop main. For a copy of the desktop files
# that is not a git checkout, give its commit in DESKTOP_COMMIT. The copied
# files are used unchanged; only android-host.js, android-start.js and
# android.css are written
# for Android. Review the diff, update docs/ORIGIN.md, then run the tests.
set -eu

desktop=${1:?usage: scripts/update-core.sh /path/to/leanbook}
here=$(cd "$(dirname "$0")/.." && pwd)
assets="$here/app/src/main/assets/reader"

cpp="$here/app/src/main/cpp"
tests="$here/native-tests/desktop"

# The reader page: the desktop's files and the pinned fonts from its
# node_modules (run "npm ci" in the desktop checkout first). reader.html gets
# three lines, after reader.css, before text.js and after reader.js, for the
# Android files; nothing else changes.
rm -rf "$assets/fonts"
mkdir -p "$assets/fonts"
cp "$desktop/assets/reader.css" "$desktop/assets/reader.js" "$desktop/assets/find.js" \
  "$desktop/assets/text.js" "$assets/"
sed -e 's#^\(    <link rel="stylesheet" href="/reader.css" />\)$#\1\n    <link rel="stylesheet" href="/android.css" />#' \
  -e 's#^\(    <script src="/text.js" defer></script>\)$#    <script src="/android-host.js" defer></script>\n\1#' \
  -e 's#^\(    <script src="/reader.js" defer></script>\)$#\1\n    <script src="/android-start.js" defer></script>#' \
  "$desktop/assets/reader.html" > "$assets/reader.html"
test "$(grep -c 'android' "$assets/reader.html")" = 3
for font in ibm-plex-sans/files/ibm-plex-sans-latin-400-normal.woff2 \
  ibm-plex-sans/files/ibm-plex-sans-latin-500-normal.woff2 \
  ibm-plex-sans/files/ibm-plex-sans-latin-600-normal.woff2 \
  ibm-plex-serif/files/ibm-plex-serif-latin-600-normal.woff2 \
  ibm-plex-mono/files/ibm-plex-mono-latin-400-normal.woff2; do
  cp "$desktop/node_modules/@fontsource/$font" "$assets/fonts/"
done
# The licence notices ship in the APK beside the fonts they cover.
cp "$here/THIRD_PARTY_NOTICES.md" "$here/app/src/main/assets/THIRD_PARTY_NOTICES.md"

# The core, whole and unchanged, with miniz and pugixml and their licences.
# HostText.inc is what the desktop build writes from text.js with its own
# script (Node.js).
rm -rf "$cpp/core" "$cpp/miniz" "$cpp/pugixml"
mkdir -p "$cpp/core" "$cpp/miniz" "$cpp/pugixml"
cp "$desktop"/src/core/*.cpp "$desktop"/src/core/*.h "$cpp/core/"
node "$desktop/scripts/host-text.mjs" "$cpp/core/HostText.inc"
cp "$desktop/third_party/miniz/miniz.c" "$desktop/third_party/miniz/miniz.h" \
  "$desktop/third_party/miniz/LICENSE" "$cpp/miniz/"
cp "$desktop/third_party/pugixml/pugixml.cpp" "$desktop/third_party/pugixml/pugixml.hpp" \
  "$desktop/third_party/pugixml/pugiconfig.hpp" "$desktop/third_party/pugixml/LICENSE.md" "$cpp/pugixml/"

# The desktop's own tests of the core and of the host rules, its book
# generator and Find cases, and its inspect tool, run on the copy above.
rm -rf "$tests"
mkdir -p "$tests/core" "$tests/hosts" "$tests/windows" "$tests/fixtures" "$tests/inspect"
for file in CoreTests.cpp BookmarkTests.cpp ServeTests.cpp FindTests.cpp FuzzOpen.cpp TestZip.cpp TestZip.h; do
  cp "$desktop/tests/core/$file" "$tests/core/"
done
cp "$desktop/tests/hosts/HostLogicTests.cpp" "$tests/hosts/"
cp "$desktop/src/windows/WebViewStart.h" "$tests/windows/"
cp "$desktop/tests/fixtures/make_books.py" "$desktop/tests/fixtures/check_books.py" \
  "$desktop/tests/fixtures/find-cases.txt" "$tests/fixtures/"
cp "$desktop/tools/inspect/main.cpp" "$tests/inspect/"

cd "$here"
{
  echo "# Written by scripts/update-core.sh from desktop LeanBook commit ${DESKTOP_COMMIT:-$(git -C "$desktop" rev-parse HEAD)}"
  echo "# The desktop's reader.html, before the three Android lines: $(sha256sum "$desktop/assets/reader.html" | cut -d' ' -f1)"
  find app/src/main/assets/reader app/src/main/cpp/core app/src/main/cpp/miniz \
    app/src/main/cpp/pugixml native-tests/desktop -type f \
    ! -name android-host.js ! -name android-start.js ! -name android.css | LC_ALL=C sort | xargs sha256sum
} > third_party/desktop-files.sha256
echo "Updated. Review the diff, then run the tests."
