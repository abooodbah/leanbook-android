# Changelog

All notable changes to LeanBook for Android. The project follows semantic
versioning. Each entry is also the text of that version's GitHub release.

## [0.1.0] - 2026-12-19

LeanBook for Android 0.1.0 is the first version: a small, read-only EPUB
reader. It has the reader page and the C++ core of desktop LeanBook at
commit `be1a1de`, which has no tag yet. It is a pre-release, and it is not
on Google Play.

### Added

- EPUB 2 and EPUB 3 books without DRM open from Files, Gmail, Drive and a
  browser's downloads with "Open with", from a share, and from the Open
  button. Only `content://` addresses are read, with the grant of the app
  that sent the book, and the book is never changed.
- The desktop's reader page and core: contents from the navigation
  document or `toc.ncx`, right-to-left books and vertical Japanese text in
  the book's own direction, fonts obfuscated by the EPUB method restored,
  DRM refused with a message, and a notice for fixed-layout books.
- A chapter is shown in a sandboxed frame. Scripts, forms and embedded
  frames in a book are removed, and the app answers every request the page
  makes itself and refuses the rest.
- A Contents button and sheet, with Find in the whole book above the list.
- The scrolling view, and the paged view, where a swipe or a tap in the
  outer fifth of the screen turns the page the way the book reads.
- Footnotes and links inside the book. Back closes an open sheet first,
  then returns after a link, a footnote, a contents entry or a Find result.
- The place in each book is kept by the desktop's book key, so it follows
  a moved or renamed file. It is kept in `places.txt` in the app's
  no-backup folder, with no text from the book.
- A settings sheet: five themes, the interface in English, Simplified
  Chinese or Japanese (or the phone's language), text size, line spacing,
  page width, the book's fonts or the reader's own, the view, columns, a
  button that forgets every reading place, and the version.
- No permissions at all, so no network. WebView's usage metrics and Safe
  Browsing lookups are off, and Android backup is off.

### Known gaps

- Every number below comes from an emulator. A real phone has not been
  measured.
- On the emulator LeanBook is drawn later than LeanDoc for Android 0.4.0
  after a cold start. The time is in the WebView's first frames on the
  emulator's software GPU; `PROGRESS.md` has the details.
- The core's output is shown to match the desktop core's on x86_64 only.
- In 4 emulator test runs the first swipe after a long chapter opened did
  not turn the page. In the one run with a log, no touch event reached the
  page. The tests now wait until the page is drawn. Whether this can happen
  to a person on a slow phone is not known.
- The note beside the reading positions says "on this computer only", the
  desktop's words.

### Measured

On an API 34 emulator in GitHub Actions (x86_64, software GPU), against
LeanDoc for Android 0.4.0 built in the same job. Medians with the range,
from 18 cold starts per app in 6 rounds, the order flipped each round; the
empty app's first frame (765 ms) is taken off the times. Run
https://github.com/abooodbah/leanbook-android/actions/runs/50482215596.

| | LeanBook 0.1.0 | LeanDoc for Android 0.4.0 |
| --- | --- | --- |
| Installed from the bundle, arm64-v8a (bytes) | 746,550 | 1,016,579 |
| Installed from the bundle, armeabi-v7a (bytes) | 542,604 | 826,945 |
| Installed from the bundle, x86_64 (bytes) | 758,747 | 1,046,296 |
| First frame, small file (ms) | 270 (143 to 364) | 327 (224 to 416) |
| Drawn, small file (ms) | 2,597 (597 to 3,125) | 1,992 (855 to 2,178) |
| Drawn, biggest file (ms, 2 starts) | 3,771 (3,591 to 3,951) | 4,925 (3,085 to 6,766) |
| PSS with the biggest file, app and renderer (KB, 2 starts) | 172,987 (143,840 to 202,135) | 247,357 (212,506 to 282,208) |
