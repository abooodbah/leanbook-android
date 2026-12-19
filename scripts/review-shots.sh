#!/usr/bin/env bash
# Captures one review screenshot of the phone layout on a running emulator:
#
#   scripts/review-shots.sh paged-light|paged-dark|scroll-light|scroll-dark|zh-320|ja-320|large-text|rtl
#
# Set up like scripts/screenshots.sh: the debug app and the test APK's book
# provider, generated books, settings written before the app starts, and the
# status bar in demo mode. The 320 dp shots change the display density, so
# the 1080 px screen is 320 dp wide.
set -euo pipefail

PKG=io.github.abooodbah.leanbook
BOOKS=content://io.github.abooodbah.leanbook.books/file
shot=$1

book=thousand-pages.epub theme=light language=en view=paged size=100 density=0 font=1.0 swipes=0
case "$shot" in
  paged-light) ;;
  paged-dark) theme=dark ;;
  scroll-light) view=scroll book=small.epub swipes=6 ;;
  scroll-dark) view=scroll book=small.epub swipes=6 theme=dark ;;
  zh-320) language=zh-CN density=540 ;;
  ja-320) language=ja density=540 ;;
  large-text) density=540 font=2.0 ;;
  rtl) book=arabic-rtl.epub size=200 ;;
  *) echo "unknown screenshot $shot" >&2; exit 2 ;;
esac

mkdir -p screenshots
adb install -r app/build/outputs/apk/debug/app-debug.apk >/dev/null
adb install -r app/build/outputs/apk/androidTest/debug/app-debug-androidTest.apk >/dev/null

adb shell cmd uimode night "$([ "$theme" = dark ] && echo yes || echo no)"
adb shell settings put system font_scale "$font"
[ "$density" = 0 ] || adb shell wm density "$density"
adb shell settings put global sysui_demo_allowed 1
demo() { adb shell am broadcast -a com.android.systemui.demo -e command "$@" >/dev/null; }
demo enter
demo clock -e hhmm 0900
demo battery -e level 100 -e plugged false
demo network -e wifi hide -e mobile hide -e airplane hide
demo notifications -e visible false

adb shell am force-stop "$PKG"
prefs="<?xml version='1.0' encoding='utf-8' standalone='yes' ?>
<map>
    <string name=\"Theme\">$theme</string>
    <string name=\"Language\">$language</string>
    <string name=\"View\">$view</string>
    <string name=\"TextSize\">$size</string>
</map>"
adb shell "run-as $PKG sh -c 'mkdir -p shared_prefs && cat > shared_prefs/reader.xml'" <<<"$prefs"

adb shell am start-activity -W -n "$PKG/.MainActivity" -a android.intent.action.VIEW \
  -d "$BOOKS/$book" -t application/epub+zip --grant-read-uri-permission >/dev/null
sleep 12
for _ in $(seq 1 "$swipes"); do
  adb shell input swipe 540 1500 540 400 200
  sleep 1
done
sleep 2
adb exec-out screencap -p > "screenshots/$shot.png"
echo "captured screenshots/$shot.png"
