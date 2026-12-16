#!/bin/sh
# Copies the desktop LeanBook files this app uses from a checkout of the
# desktop repository, then rewrites third_party/desktop-files.sha256.
#
#   scripts/update-core.sh /path/to/leanbook
#
# Run it on a checkout of a desktop release tag (or the commit named in
# docs/ORIGIN.md), never on desktop main. For a copy of the desktop files
# that is not a git checkout, give its commit in DESKTOP_COMMIT. The copied
# files are used unchanged; only android-host.js and android.css are written
# for Android. Review the diff, update docs/ORIGIN.md, then run the tests.
set -eu

desktop=${1:?usage: scripts/update-core.sh /path/to/leanbook}
here=$(cd "$(dirname "$0")/.." && pwd)
assets="$here/app/src/main/assets/reader"

mkdir -p "$assets"
cp "$desktop/assets/text.js" "$assets/"

cd "$here"
{
  echo "# Written by scripts/update-core.sh from desktop LeanBook commit ${DESKTOP_COMMIT:-$(git -C "$desktop" rev-parse HEAD)}"
  find app/src/main/assets/reader -type f \
    ! -name android-host.js ! -name android.css | LC_ALL=C sort | xargs sha256sum
} > third_party/desktop-files.sha256
echo "Updated. Review the diff, then run the tests."
