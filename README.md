# LeanBook for Android

LeanBook is a small, read-only EPUB reader. It opens a book, shows one
chapter at a time, and remembers where you stopped. Nothing in a book runs,
and nothing a book points to is fetched.

This is the Android version of [LeanBook](https://github.com/abooodbah/leanbook)
for Windows and Linux. It uses the desktop's reader page and C++ core, drawn
by the Android System WebView that is already on the phone.

LeanBook for Android 0.1.1 is a pre-release on GitHub:
https://github.com/abooodbah/leanbook-android/releases/tag/v0.1.1. It is
not on Google Play. CI builds and tests it on every change.

## What it opens

- EPUB 2 and EPUB 3 books without DRM (`.epub`), from a file manager, a
  mail attachment or a browser's downloads with "Open with", from a share,
  or with the Open button.
- The contents from the book's navigation document or `toc.ncx`.
- Right-to-left books, such as Arabic and Hebrew, and vertical Japanese
  text, in the page direction the book asks for.
- Books whose fonts are obfuscated by the method the EPUB standard
  publishes.

A book with DRM gets a message that it is protected. LeanBook does not try
to remove or get round DRM. A fixed-layout book opens with a notice that
its pages may not look as designed. `.mobi`, `.azw3`, `.fb2` and PDF files
are not opened, and audio and video are not played.

## Reading

- One book at a time. Opening another book closes the one shown, after its
  place is saved.
- Tap the dot before Settings in the phone's top bar to change the theme.
- A round Contents button at the bottom right opens the contents, with Find
  in the whole book above the list.
- The chapter and page buttons are one row of icons under the page.
- A scrolling view, or a paged view where a swipe or a tap in the outer
  fifth of the screen turns the page.
- Footnotes and links inside the book work. Android's back closes an open
  sheet first, then returns after a link, a footnote, a contents entry or a
  Find result.
- The place in each book is kept for the book, not the file, so it follows
  a moved or renamed file. Turning the phone keeps it too.
- Bookmarks. The bookmark button in the Contents sheet marks the place
  shown. The Bookmarks list there names each one by its chapter and how far
  into the chapter it is, goes to it with a tap, and removes it.
- A settings sheet: theme (System, Light, Dark, Dim, Dusk), the interface
  language (English, Simplified Chinese, Japanese, Russian, or the phone's), text
  size, line spacing, page width, the book's fonts or the reader's own,
  the view, columns, a button that forgets every reading place, and
  another that removes every bookmark.

## Safety and privacy

- No permissions at all. Without the internet permission the app cannot
  open a network connection. CI checks the release APK for this.
- Every book is treated as untrusted. A chapter is shown in a sandboxed
  frame; scripts, event handlers, forms, plug-ins and embedded frames are
  removed, as on the desktop. The app answers every request the page makes
  itself and refuses the rest.
- The book is read through the grant of the intent that brought it, and is
  never changed. When an app sends a stream instead of a file, the book is
  copied to the app's cache folder and the copy is deleted as soon as it
  is open.
- The reading places are kept in `places.txt` and the bookmarks in
  `bookmarks.txt`, in the app's no-backup folder, with no text from the
  books. Android backup is off, so neither moves to a new phone.
- WebView's usage metrics and Safe Browsing lookups are off.
- A web link in a book opens in your browser only when you tap it.

`docs/SPEC.md` has the details, and `store/data-safety.md` the answers for
Google Play.

## Measured numbers

From run https://github.com/abooodbah/leanbook-android/actions/runs/50482215596,
on an API 34 emulator in GitHub Actions (x86_64, software GPU), not on a
phone. LeanDoc for Android 0.4.0, the app LeanBook was started from, is
measured in the same job. Medians with the range, from 18 cold starts per
app; the time of the empty app's first frame is taken off.

| | LeanBook 0.1.0 | LeanDoc for Android 0.4.0 |
| --- | --- | --- |
| Installed from the bundle, arm64-v8a (bytes) | 746,550 | 1,016,579 |
| Installed from the bundle, armeabi-v7a (bytes) | 542,604 | 826,945 |
| Installed from the bundle, x86_64 (bytes) | 758,747 | 1,046,296 |
| First frame, small file (ms) | 270 (143 to 364) | 327 (224 to 416) |
| Drawn, small file (ms) | 2,597 (597 to 3,125) | 1,992 (855 to 2,178) |

Version 0.1.1 is 1,868 bytes larger in each ABI (arm64-v8a 748,418,
armeabi-v7a 544,472, x86_64 760,615). Its start time is within the
the spread of two runs of 0.1.0; `CHANGELOG.md` has the runs.

LeanBook is drawn later than LeanDoc on the emulator. `PROGRESS.md` says
where the time goes, and has the rest of the numbers. A real phone has not
been measured yet.

## Install

The release has these files, each with a `.sha256` file beside it:

- `LeanBook-0.1.1.apk`, the app for phones, signed with the release key.
- `LeanBook-0.1.1.aab`, the same app as a bundle.
- `LeanBook-0.1.1-debug.apk`, a debug build, for reports.

Check a download, then install it:

```sh
sha256sum -c LeanBook-0.1.1.apk.sha256
gh attestation verify LeanBook-0.1.1.apk --repo abooodbah/leanbook-android
adb install LeanBook-0.1.1.apk
```

On the phone itself, open the APK from Files. Android asks you to allow
installs from that app. LeanBook needs Android 8 or later.

## Build

Needs JDK 17, the Android SDK with platform 36, and NDK 28.2.13676358.

```sh
./gradlew assembleDebug        # app/build/outputs/apk/debug/app-debug.apk
./gradlew testDebugUnitTest    # JVM tests
./gradlew connectedDebugAndroidTest   # on a running emulator or phone
```

The desktop files in the app are pinned to a desktop commit;
`docs/ORIGIN.md` lists them and how to bring in a later desktop release.

## Store listing and site

- `store/` holds the Google Play listing text, the data safety and content
  rating answers, the icon, the feature graphic and the screenshots, and
  `store/closed-test.md`, the plan for Play's closed test.
- `fastlane/metadata/android/en-US/` holds the same text and images in
  fastlane's layout.
- `site/` is a static page for GitHub Pages (`site/README.md`).
- `tools/store-graphics/make.py` draws the icon and feature graphic.
  `scripts/screenshots.sh` takes each screenshot on the emulator in CI, from
  books made by the desktop's `make_books.py`, with invented titles and
  names.

## Licence

MIT. `THIRD_PARTY_NOTICES.md` lists the code and fonts from others.
