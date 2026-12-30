# Changelog

All notable changes to LeanBook for Android. The project follows semantic
versioning. Each entry is also the text of that version's GitHub release.

## Unreleased

## [0.2.0] - 2026-12-30

LeanBook for Android 0.2.0 adds bookmarks and a Russian interface.

### Added

- Bookmarks, as in the desktop LeanBook. The bookmark button in the Contents
  sheet marks the place shown. The Bookmarks list there names each one by
  its chapter and how far into the chapter it is, goes to it with a tap, and
  removes it. They are kept on the phone in a file of their own, with no
  text from the books. Forgetting the reading positions leaves them, and
  Settings has a separate button that removes them all.
- A Russian interface, with the desktop LeanBook's words. It follows a
  Russian phone, and Settings has a Language choice for Русский.
- Tap the dot before Settings in the phone's top bar to cycle through the
  five themes. The choice is saved in Settings.

### Changed

- Find reads a book's text without building each chapter's page first.

### Fixed

- The page of a vertical chapter no longer stays far wider than its text
  after larger text is made smaller again.
- The page of a vertical chapter is given its height from the boxes around
  it, so the text no longer risks breaking into other columns by turns, as
  seen on Windows.
- Going to the start of the chapter that is open, by its entry in the
  contents, no longer returns to an earlier place when the size changes.

### Known gaps

- Every number below comes from an emulator. Nothing in this version was
  tried on a real phone.
- The new bookmark texts in Chinese, Japanese and Russian have not been
  checked by a native reader.
- The notes in Settings about reading places and bookmarks say "on this
  computer" on a phone.
- The gaps listed for 0.1.0 about the desktop core on x86_64 only, a lost
  first swipe on a slow phone and a slower first page than LeanDoc for
  Android after a cold start still apply.

### Measured

On an API 34 emulator in GitHub Actions (x86_64, software GPU), this code
against 0.1.1 with the theme dot, both built and run in turns in one job
(run https://github.com/abooodbah/leanbook-android/actions/runs/52730638289):

- A search through the whole 1,000-page test book for a word that is not in
  it takes 64% less time in the core.
- No change is measured in the time to draw a book or in memory.

## [0.1.1] - 2026-12-20

LeanBook for Android 0.1.1 changes where the buttons are on a phone. The
reader, the books it opens and the permissions (none) are the same as in
0.1.0. Wide screens look the same as before.

### Changed

- The chapter and page buttons are one row of icons below the page:
  previous chapter, previous page, the position, next page, next chapter.
  They were two rows of words. Each button is still a full-size touch
  target, and each has its name for TalkBack.
- The Contents button is a round button at the bottom right, just above
  that row, where a thumb reaches it. It was in the top bar. It is hidden
  while a sheet or the settings are open. It sits just above the row
  wherever the row is on the screen, so it never covers a row button, and
  the scrolling view ends clear of it.
- The README and the spec describe the new buttons, and the store and site
  screenshots show them.

### Known gaps

- Every number below comes from an emulator. A real phone has not been
  measured.
- LeanBook is still drawn later than LeanDoc for Android 0.4.0 after a
  cold start on the emulator, as in 0.1.0.
- The gaps listed for 0.1.0 about the desktop core on x86_64 only, a lost
  first swipe on a slow phone, and the reading-position note's wording
  still apply.

### Measured

On an API 34 emulator in GitHub Actions (x86_64, software GPU), with
LeanDoc for Android 0.4.0 built in the same job. Medians with the range
from 18 cold starts per app. "Drawn" is the time to the first fully drawn
page of a small book. The 0.1.0 code was measured twice, in runs
https://github.com/abooodbah/leanbook-android/actions/runs/50572805658 and
https://github.com/abooodbah/leanbook-android/actions/runs/50603640659. The
0.1.1 code was measured in run
https://github.com/abooodbah/leanbook-android/actions/runs/50609707035.

| | LeanBook 0.1.0, run 1 | LeanBook 0.1.0, run 2 | LeanBook 0.1.1 |
| --- | --- | --- | --- |
| Installed from the bundle, arm64-v8a (bytes) | 746,550 | 746,550 | 748,418 |
| Installed from the bundle, armeabi-v7a (bytes) | 542,604 | 542,604 | 544,472 |
| Installed from the bundle, x86_64 (bytes) | 758,747 | 758,747 | 760,615 |
| First frame, small file (ms) | 186 (74 to 343) | 171 (76 to 346) | 134 (35 to 282) |
| Drawn, small file (ms) | 2,091 (1,821 to 2,476) | 2,163 (626 to 2,429) | 2,121 (657 to 2,634) |
| Drawn, biggest file (ms) | 2,625 (2,612 to 2,638) | 2,376 (2,191 to 2,562) | 2,645 (2,508 to 2,783) |

The installed size grew by 1,868 bytes in each ABI. The time to draw the
small file in 0.1.1 (2,121 ms) lies between the two runs of 0.1.0 (2,091
and 2,163 ms), so I measure no change in start time. The time for the
biggest file was 2,645 ms, against 2,625 and 2,376 ms; the 0.1.0 runs
differ from each other by 249 ms there.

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
