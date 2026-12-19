# Progress

Updated with every merge. The next session starts here.

## The request

Build LeanBook for Android: a read-only EPUB reader, the Android version of
desktop LeanBook, started from LeanDoc for Android 0.4.0 as the skeleton
(`docs/ORIGIN.md`). Desktop LeanBook has no `v0.1.0` tag yet, so everything
is ported from commit `be1a1de`, its main head when this round started.
Decisions are in `docs/SPEC.md`.

## Plan

One pull request per step. Each starts with a commit that holds only tests
and fails in CI, then the code, then any further tests. Each is merged when
CI is green. Branch names start with `book/`.

1. Skeleton: the renamed project, CI on an emulator at API 34 and API 26,
   licence notices, `docs/ORIGIN.md`, `docs/SPEC.md`, this file, and an
   empty screen with an Open button.
2. Core: the desktop core built with the NDK, the JNI layer, a test that the
   core built for Android gives byte-identical output to the desktop core
   for every generated book, and damaged files run in CI.
3. Reading: the reader page, the host addresses and refusals, "Open with"
   and the Open button, the safety tests, contents, the scrolling view,
   links and footnotes, and the remembered place.
4. Phone features: the paged view, Find, the text settings, themes,
   languages and the settings sheet.
5. Store and site: `store/`, fastlane metadata, `store/closed-test.md`, the
   site, and a README with measured numbers.
6. Version 0.1.0: the version pull request, `docs/releases/v0.1.0.md`,
   `CHANGELOG.md`, and the tag and release commands below.

## Done

- Step 1, skeleton: [#1](https://github.com/abooodbah/leanbook-android/pull/1), merged as `f59fed5`. 17 JVM tests, 3 instrumented tests on API 26 and API 34. 14 mutations (10 JVM, 4 device), all caught.
- Step 2, core: [#2](https://github.com/abooodbah/leanbook-android/pull/2), merged as `b7cf094`. 17 JVM tests, 10 instrumented tests on API 26 and API 34, the desktop core tests on the host, the desktop core's output matched for 17 books, 23,078 fuzz runs without a crash. 8 mutations; the device ones run on main after the merge.

- Step 3, reading: [#3](https://github.com/abooodbah/leanbook-android/pull/3), merged as `833668e`. 22 JVM tests, 29 instrumented tests on API 26 and API 34. The first measurements against LeanDoc for Android 0.4.0 (below).

- Step 4, phone features: [#4](https://github.com/abooodbah/leanbook-android/pull/4), merged as `42901a6`. 22 JVM tests, 44 instrumented tests on API 34 and 44 on API 26 (1 skipped there: the per-app language needs API 33). Page turns by swipe and by a tap near the edge, chapter buttons that wrap at 320 dp in every language.

## In progress

- Step 5, store and site, branch `book/store`, [#5](https://github.com/abooodbah/leanbook-android/pull/5): `store/`, fastlane metadata, `store/closed-test.md`, `site/`, the README, and screenshots taken on the emulator in CI.

## Remaining

Step 6.

## Owner decisions still open

- Google Play needs a privacy policy address for the listing. The site has
  no privacy policy page for LeanBook yet.
- The site is not deployed: GitHub Pages has to be turned on in the
  repository's settings.
- The release bundle has to be signed with the owner's upload key, which
  this repository never holds.

## Known gaps

- Byte identity with the desktop core is shown on x86_64 only (host and emulator). arm64 needs a real phone.
- Start: "drawn" is slower than LeanDoc 0.4.0 on the emulator (see below).
- The swipe test (`PagedViewTest.aSwipeToTheSideTurnsThePage`) failed in 3 of 16 emulator jobs in #5: the first swipe after the long chapter opened did not turn the page. The cause is not known. A failed run now logs the chapter's touch events.

## Measured numbers

All from an API 34 emulator in GitHub Actions (x86_64, software GPU), not a
phone. LeanDoc for Android 0.4.0 is built from its tag in the same job.

Step 3, run https://github.com/abooodbah/leanbook-android/actions/runs/50466152772
(the measuring job ran twice: the first try stopped on a Maven 429 before
measuring). Medians with the range; times have the empty app's first frame
(455 ms) taken off; 18 cold starts per app in 6 rounds, the order flipped
each round.

| | LeanBook | LeanDoc for Android 0.4.0 |
| --- | --- | --- |
| Installed from the bundle, arm64-v8a (bytes) | 745,262 | 1,016,579 |
| Installed from the bundle, armeabi-v7a (bytes) | 541,316 | 826,945 |
| Installed from the bundle, x86_64 (bytes) | 757,459 | 1,046,296 |
| First frame, small file (ms) | 155 (38 to 247) | 159 (67 to 273) |
| Drawn, small file (ms) | 1,437 (387 to 1,647) | 1,027 (407 to 1,268) |
| Drawn, biggest file (ms, 2 starts) | 1,961 (1,893 to 2,030) | 2,546 (1,690 to 3,402) |
| PSS with the biggest file, app and renderer (KB, 2 starts) | 185,479 (143,547 to 227,411) | 305,461 (304,871 to 306,052) |
| Scrolling the long file: frames, janky, 90th percentile | 233, 168 (72%), 81 ms | 177, 142 (80%), 101 ms |

The aim of starting no slower than LeanDoc is missed on "drawn": about
410 ms slower at the median (+40%). The first frame is the same. LeanBook's
drawn times are in two groups: 387 and 466 ms in 2 of 18 starts, 1,242 to
1,647 ms in the rest. Where the time goes, from the phase log and
`dumpsys gfxinfo framestats` in the same job:

- LeanBook is ready for the book sooner (reader ready 542 against 580 ms
  after the activity starts), and the core opens the book by 206 ms.
- The emulator draws the WebView's first frames on its software GPU, and
  one frame takes 500 to 950 ms of GPU time in both apps.
- LeanDoc sends its document in a message, so it renders before that
  frame. LeanBook's chapter is an iframe, and the iframe's navigation waits
  for the main thread, which waits for that frame. When the chapter request
  gets in before the frame (2 starts of 18), LeanBook is drawn in under
  500 ms.

This was not changed: the time is in the WebView's drawing on the
emulator, not in LeanBook's code. A real phone with a GPU should be
measured before this counts as a regression.

Step 4, run https://github.com/abooodbah/leanbook-android/actions/runs/50471309655,
the same way (the empty app's first frame was 555 ms in this run):

| | LeanBook | LeanDoc for Android 0.4.0 |
| --- | --- | --- |
| Installed from the bundle, arm64-v8a (bytes) | 746,430 | 1,016,579 |
| First frame, small file (ms) | 151 | 209 |
| Drawn, small file (ms) | 1,471 (379 to 1,712) | 1,235 (452 to 1,420) |
| Drawn, biggest file (ms, 2 starts) | 2,395 | 3,192 |
| PSS with the biggest file, app and renderer (KB, 2 starts) | 172,885 | 258,846 |

The paged view and the settings sheet added 1,168 bytes to the arm64
install.

## Decisions made

- The repository is public; GitHub's standard runners cost nothing.
- The app origin is the desktop Windows host's `https://app.leanbook.invalid/`
  (`docs/SPEC.md` section 3).
- One book at a time and no recent-files list, as LeanDoc for Android keeps
  none (`docs/SPEC.md` section 5).
