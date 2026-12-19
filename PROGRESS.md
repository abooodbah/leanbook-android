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

- Step 5, store and site: [#5](https://github.com/abooodbah/leanbook-android/pull/5), merged as `51b7d5d`. 28 JVM tests, 44 instrumented tests on API 34 and 44 on API 26 (1 skipped there). The Play listing text and answers, fastlane metadata, the site, the README, and four screenshots taken on the emulator in CI.

## In progress

- Step 6, version 0.1.0, branch `book/release`, [#6](https://github.com/abooodbah/leanbook-android/pull/6).

## Remaining

After #6 is merged, the owner tags and releases 0.1.0 (below). Then the
README and the site can offer the download: that change waits in its own
pull request until the release exists.

## Tag and release 0.1.0

This session tries the tag once. If GitHub refuses it (HTTP 403), the owner
runs these from a clone of this repository, on the merge commit of #6:

```sh
git fetch origin
git checkout <merge commit of #6>
git tag -a v0.1.0 -m "LeanBook for Android 0.1.0"
git push origin v0.1.0
gh release create v0.1.0 --repo abooodbah/leanbook-android --verify-tag --prerelease \
  --title "LeanBook for Android 0.1.0" --notes-file docs/releases/v0.1.0.md
gh workflow run release.yml --repo abooodbah/leanbook-android -f tag=v0.1.0
```

The "Release files" workflow needs the release key in the repository
secrets `RELEASE_KEYSTORE_BASE64`, `RELEASE_KEYSTORE_PASSWORD` and
`RELEASE_KEY_ALIAS`, and its certificate's SHA-256 in the repository
variable `RELEASE_CERT_SHA256`. It fails with a message if any is missing.
For Google Play, `gh workflow run play-bundle.yml -f tag=v0.1.0` builds the
bundle with the upload key (`UPLOAD_KEYSTORE_BASE64`,
`UPLOAD_KEYSTORE_PASSWORD`, `UPLOAD_KEY_ALIAS`). This session cannot see
whether those secrets are set.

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
- The swipe test (`PagedViewTest.aSwipeToTheSideTurnsThePage`) failed in 3 of 18 emulator jobs in #5: the first swipe after the long chapter opened did not turn the page. The cause is not known. A failed run now logs the chapter's touch events.

## Measured numbers

All from an API 34 emulator in GitHub Actions (x86_64, software GPU), not a
phone. LeanDoc for Android 0.4.0 is built from its tag in the same job.

Version 0.1.0, run https://github.com/abooodbah/leanbook-android/actions/runs/50480749830
(the head of #5, the same app as #6). Medians with the range, from 18 cold
starts per app in 6 rounds, the order flipped each round; times have the
empty app's first frame (510 ms) taken off.

| | LeanBook | LeanDoc for Android 0.4.0 |
| --- | --- | --- |
| Installed from the bundle, arm64-v8a (bytes) | 746,554 | 1,016,579 |
| Installed from the bundle, armeabi-v7a (bytes) | 542,608 | 826,945 |
| Installed from the bundle, x86_64 (bytes) | 758,751 | 1,046,296 |
| First frame, small file (ms) | 206 (125 to 336) | 232 (154 to 352) |
| Drawn, small file (ms) | 1,847 (412 to 2,367) | 1,375 (484 to 1,587) |
| Drawn, biggest file (ms, 2 starts) | 2,706 (2,691 to 2,721) | 3,464 (2,339 to 4,590) |
| PSS with the biggest file, app and renderer (KB, 2 starts) | 173,883 (144,462 to 203,305) | 245,536 (212,150 to 278,922) |
| Scrolling the long file: frames, janky, 90th percentile | 190, 168 (88%), 97 ms | 132, 122 (92%), 117 ms |

Drawn is 472 ms later than LeanDoc at the median (+34%). The empty app's
first frame was 510 ms here against 455 ms in step 3, so the emulator was
slower in this run; compare the two apps within one run, not across runs.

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
