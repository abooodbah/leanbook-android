#!/usr/bin/env bash
# Captures one store screenshot on a running emulator:
#
#   scripts/screenshots.sh light|dark|arabic|japanese
#
# Every shot is in the paged view, so the row of chapter and page buttons and
# the floating Contents button show. The debug app and the instrumented test
# APK are installed first; the test APK's book provider serves a generated book as a content:// URI, the way a
# file manager shares it. Every book is made by the desktop's committed
# make_books.py, with invented titles and names. The app's settings are
# written before it starts, under the desktop's names. The status bar is put
# in demo mode so it shows a fixed time and no notifications.
set -euo pipefail

PKG=io.github.abooodbah.leanbook
BOOKS=content://io.github.abooodbah.leanbook.books/file
shot=$1

# book, theme, interface language, and whether to go on to the next chapter
# (the small book opens on its cover picture; "next" opens its first chapter from the contents).
case "$shot" in
  light) book=small.epub theme=light language=en next=yes ;;
  dark) book=small.epub theme=dark language=en next=yes ;;
  arabic) book=arabic-rtl.epub theme=light language=en next=no ;;
  japanese) book=japanese-vertical.epub theme=dusk language=ja next=no ;;
  *) echo "unknown screenshot $shot" >&2; exit 2 ;;
esac

mkdir -p screenshots
adb install -r app/build/outputs/apk/debug/app-debug.apk >/dev/null
adb install -r app/build/outputs/apk/androidTest/debug/app-debug-androidTest.apk >/dev/null

adb shell cmd uimode night "$([ "$theme" = light ] && echo no || echo yes)"
adb shell settings put global sysui_demo_allowed 1
demo() { adb shell am broadcast -a com.android.systemui.demo -e command "$@" >/dev/null; }
demo enter
demo clock -e hhmm 0900
demo battery -e level 100 -e plugged false
demo network -e wifi hide -e mobile hide -e airplane hide
demo notifications -e visible false

adb shell am force-stop "$PKG"
# The debug build lets run-as write the app's own preferences.
prefs="<?xml version='1.0' encoding='utf-8' standalone='yes' ?>
<map>
    <string name=\"Theme\">$theme</string>
    <string name=\"Language\">$language</string>
    <string name=\"View\">paged</string>
</map>"
adb shell "run-as $PKG sh -c 'mkdir -p shared_prefs && cat > shared_prefs/reader.xml'" <<<"$prefs"

adb shell am start-activity -W -n "$PKG/.MainActivity" -a android.intent.action.VIEW \
  -d "$BOOKS/$book" -t application/epub+zip --grant-read-uri-permission >/dev/null
# Rendering under the emulator's software GPU is slow; wait for it to settle.
sleep 12
if [ "$next" = yes ]; then
  # The small book opens on its cover picture. Open the contents with a tap
  # on the floating button at the bottom right, then on the first entry.
  # The pixel_2 profile is 1080 x 1920, so both are always there. (A key
  # does not reach the page: the WebView has no focus until it is touched.)
  adb shell input tap 977 1543
  sleep 4
  adb shell input tap 140 845
  sleep 8
fi
adb exec-out screencap -p > "screenshots/$shot.png"
echo "captured screenshots/$shot.png"
