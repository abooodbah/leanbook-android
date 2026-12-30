# LeanBook for Android specification

This file records the decisions LeanBook for Android is built on. Code and
tests follow it. When a decision changes, this file changes in the same pull
request. Section numbers in brackets, such as (desktop 4), point to the
desktop app's `docs/SPEC.md` at the commit named in `docs/ORIGIN.md`, which
this app follows unless a section here says otherwise.

## 1. What it is

A read-only reader for EPUB 2 and EPUB 3 books without DRM, for Android 8.0
(API 26) and later. It is the Android version of desktop LeanBook and the
fifth Android Lean app. It looks and behaves like the other Android Lean
apps: Kotlin, classic Views, the system WebView and the
desktop's C++ core built with the NDK for `arm64-v8a`, `armeabi-v7a` and
`x86_64`. No Compose, no AndroidX at run time, no other UI framework.

Out of scope, as on the desktop: `.mobi`, `.azw3`, `.fb2`, PDF, audio and
video, scripted content, exact fixed-layout pages, a library, editing and
accounts.

## 2. Parts

- **Core** (`app/src/main/cpp/core`): the desktop's `src/core`, copied
  unchanged by `scripts/update-core.sh` and pinned by
  `third_party/desktop-files.sha256`. It reads the book through a file
  descriptor, never writes it, and never unpacks anything to disk.
- **JNI layer** (`app/src/main/cpp/leanbook_jni.cpp`): moves strings and
  bytes across the boundary and nothing else. Every rule (which URL is
  answered, what a book part may contain, which links open, what a place
  looks like, which setting values are valid) is the desktop's C++, called
  through this layer, not written again in Kotlin.
- **Host** (`app/src/main/kotlin`): one activity with one system WebView. It
  opens the file, hands it to the core, answers the reader page's requests,
  and passes messages between the page and the core.
- **Reader** (`app/src/main/assets/reader`): the desktop's reader files,
  unchanged, plus three Android files: `android-host.js` (the bridge, the
  sheets and touch), `android-start.js` (below) and `android.css` (the phone
  layout). `reader.html` gets one line for each, and nothing else.
- **Start.** The page and the app talk through a message port, which a page
  can only be given once it runs. So that the first chapter does not wait
  for it, the page's last script, `android-start.js`, is answered by the app
  with the first messages in it: the host, the theme, the settings and the
  book. If the book is still being opened, the answer waits for at most 300
  ms, and then says nothing; the page gets the same messages through the
  port instead. The page asks for its port by asking for
  `/android-connect.js`, which is empty.

## 3. Origins and requests

The same contract as the desktop's Windows host (desktop 3).

| | Android |
| --- | --- |
| App origin | `https://app.leanbook.invalid/` |
| Reader page | `/reader.html?lang=<en, zh-CN, ja or ru>` |
| Reader assets | `/<name>` from the APK's `assets/reader/` folder |
| Book parts | `/book/<tab>/<generation>/<archive path>` |

- The WebView client's `shouldInterceptRequest` sees every request of the
  page, its frames and its workers. It answers GET requests on the app
  origin itself and answers everything else with 403, without contacting the
  network. Which URLs are answered, and with which content type, is decided
  by the desktop's `HostRules.h` (`IsAppRequest`, `PathOnOrigin`,
  `AssetPath`, `AssetContentType`) and `Library::Serve`.
- Every response carries `X-Content-Type-Options: nosniff` and
  `Cache-Control: no-store`. Book parts also carry the desktop's
  `kBookPartPolicy` as `Content-Security-Policy`.
- Navigation is allowed only where the desktop's `IsAllowedNavigation`
  allows it. New windows, downloads, file and content access, geolocation
  and permission requests are refused. Safe Browsing and WebView metrics are
  off.
- The app has no `INTERNET` permission, so the WebView's own network stack
  cannot open a connection even if a request got past the client. This is
  the second barrier, as the closed proxy is on Linux.
- A web link in a book opens only when tapped: the reader asks the app, and
  the app hands it to Android's chooser only after the desktop's
  `NormalizeExternalLink` accepts it (http, https with a host, or mailto).
- Every refused request is counted and kept for the instrumented tests.

## 4. Chapter isolation, limits, DRM and fonts

As on the desktop (desktop 4 and 5), with the core's own code: the chapter
frame's sandbox, the allow list, the rewritten URLs, the served types, the
limits, the error codes, DRM refused, obfuscated fonts restored.

How the file reaches the core:

- Only `content://` URIs are read, with the grant of the intent that brought
  them. The app never writes to the file and asks for no storage permission.
- When the provider gives a file descriptor that can seek, the core reads
  the book through it on demand, as it reads a file on the desktop, so a big
  book is never held in memory.
- Some providers give a pipe, which cannot seek. Then the app copies the
  stream into its own cache folder, up to the desktop's 2 GiB limit, and the
  core reads that copy. The core keeps its own handle on the open copy, so
  the app deletes the file right after opening it; nothing stays on disk
  while the book is read. The copy folder is also emptied when the app
  starts, in case the app stopped in the middle of a copy. A stream over
  2 GiB stops copying at the limit, and the core refuses it with its own
  "too large" message.

## 5. On a phone

- **One book at a time.** The Android app this one started from
  (`docs/ORIGIN.md`) keeps no recent-files list, so this app keeps none and
  has no tabs. Opening another book closes the
  one shown, after its place is saved. If the same book (by its key) is
  opened again from another app, it stays where it is.
- **Top bar.** Up to 760 px wide, the title, theme dot, Settings and Open share one row.
- **Contents.** Below 760 px the desktop page hides its contents pane. On a
  phone a round Contents button floats at the bottom right, 48 px across and
  16 px from the right edge, as in LeanMark for Android. It sits 16 px above
  the bottom of the page, and in the paged view 16 px above the row of
  chapter and page buttons. It opens the same pane, with Find above the
  list, in a sheet from the bottom edge. The current chapter is marked as on
  the desktop. A tapped entry closes the sheet. The button is hidden while a
  sheet or the settings are open. It never covers the page's text: where the
  WebView lacks `min()` (WebView 69), the paged page ends 56 px higher. The
  scrolling view ends 72 px below the chapter buttons so the last one
  scrolls clear of the button.
- **Chapter and page buttons.** On a phone they are one row of four icons
  and the position between them: previous chapter (double chevron),
  previous page, "Page 1 of 18", next page, next chapter. Each target is at
  least 44 by 44 px. The buttons keep their words for screen readers. In a
  right-to-left book and in vertical text the row is reversed, the chevrons
  point the way the book reads, and the position keeps the language of the
  interface. In the scrolling view only the chapter buttons show.
- **Back.** Android's back closes an open sheet first. Otherwise, after a
  link, a footnote, a contents entry or a Find result, back returns to where
  the reader was, through the reader's own history. With nothing to return
  to, back leaves the app.
- **Scrolling and paged views.** Both come from the desktop. In the paged
  view a page is one screen; a swipe to the side or a tap in the outer fifth
  of the screen turns the page. Two columns show only where the desktop
  shows them (horizontal text, each column at least 280 px). Vertical
  Japanese text works as on the desktop, with its known gaps.
- **The place in a book** uses the desktop's book key and place
  (`Places.cpp`), so it follows a moved or renamed file and a book opened
  again from another app. It is kept in the app's own `places.txt` in its
  no-backup files folder, at most 1,000 books, and Settings can clear it.
  Turning the phone keeps the place: the activity and the page are not
  recreated.
- **Bookmarks** follow the desktop's rules (desktop 7, `Bookmarks.cpp`): what
  one is, how it is named, the limits, and what happens to a damaged file, a
  failed save and a cleared place. They are in the Contents sheet, under
  Find: a switch between Contents and Bookmarks, and the button that marks
  the place shown. The top bar and the row of page buttons get no new
  control. A tapped bookmark closes the sheet and goes there, and back
  returns; its Remove button leaves the sheet open. Every control is at
  least 44 by 44 px. While the sheet is open, messages show above it.
  `bookmarks.txt` is beside `places.txt` and is written, and synced to the
  disk, before the page is told that a change is saved (`BookmarkFile.kt`).
  Forgetting the places keeps it.
- **Settings sheet.** The desktop's settings panel, as a sheet from the
  bottom: theme (System, Light, Dark, Dim, Dusk), language (System, English,
  简体中文, 日本語, Русский), text size, line spacing, page width, book or reader
  fonts, scrolling or paged view, columns, reading positions, bookmarks, and
  the app's version. Values are saved in the app's preferences under the desktop's
  names and checked with the desktop's `ReaderSettings.h`.
- **Find** across the whole book, by the desktop's rules (desktop 10),
  in the Contents sheet. The core searches on a worker thread.
- **Opening a book.** From Files, Gmail, Drive and a browser download
  (`ACTION_VIEW` with `application/epub+zip`, or `application/octet-stream`
  and `application/zip` when the name ends in `.epub`), from a share
  (`ACTION_SEND`), and from the Open button (the system file picker).

### Skipped, and why

- Drag and drop, and the command line: Android opens files through intents.
- F6 regions, keyboard shortcut lists and other keyboard-only features: a
  phone has no keyboard as a rule. The reader's keys still work with one,
  because `reader.js` is unchanged; the settings sheet does not list them.
- Tabs and the window title: one book at a time, as above.
- The Linux request guard and the WebView2 filter: `shouldInterceptRequest`
  and the missing `INTERNET` permission do that job here.
- The desktop's test flags (`--smoke-test` and the rest): the instrumented
  tests drive the real activity instead.

## 6. Languages and themes

- The reader page uses the desktop's `text.js`. The app's own strings use
  the desktop's words where the desktop has the same sentence, in English,
  Simplified Chinese (`values-zh-rCN`, which Android also uses for `zh-SG`
  and `zh-Hans`), Japanese (`values-ja`) and Russian (`values-ru`). Strings
  only Android needs stay English in every language and are listed in
  `AppStringsTest`.
- The five themes are the desktop's. The window and the system bars take
  the toolbar's colour of the theme shown.

## 7. Measurement

Each pull request that touches rendering measures a release build on an
API 34 emulator in CI, next to the app named in `docs/ORIGIN.md` at the tag
named there, built from that tag:
cold start to the first page of a small book, APK size per ABI from the
bundle and the native library sizes, total PSS after opening the biggest
generated book, and jank while scrolling and turning pages. The order of the
two builds alternates each round. Every number is labelled as an emulator's.
