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

- Step 6, version 0.1.0: [#6](https://github.com/abooodbah/leanbook-android/pull/6). Version 0.1.0 (code 1), `CHANGELOG.md`, `docs/releases/v0.1.0.md`, and the workflows for the release files and the Play bundle. Its merge commit is the commit to tag `v0.1.0` on. 33 JVM tests, 44 instrumented tests on API 34 and 44 on API 26 (1 skipped there).

## In progress

Nothing. Version 0.2.0 is released as a pre-release. The desktop files are pinned to
desktop tag `v0.3.0`.

## Remaining

The owner tags and releases 0.1.0 (below), if this session could not.
Then the pull request from branch `book/download`, which offers the
download in the README and on the site, can be merged. It stays open until
the release exists.

## Tag and release 0.2.0

Version 0.2.0 adds bookmarks and a Russian interface (see `CHANGELOG.md`).
The tag goes on the merge commit of the version pull request:

```sh
git fetch origin
git tag -a v0.2.0 -m "LeanBook for Android 0.2.0" origin/main
git push origin v0.2.0
gh release create v0.2.0 --repo abooodbah/leanbook-android --verify-tag --prerelease \
  --title "LeanBook for Android 0.2.0" --notes-file docs/releases/v0.2.0.md
gh workflow run release.yml --repo abooodbah/leanbook-android -f tag=v0.2.0
```

After the release, point the README and the site at v0.2.0.

## Tag and release 0.1.1

Version 0.1.1 changes the phone layout only (see `CHANGELOG.md`). The owner
tags and releases it. The tag goes on the merge commit of the version pull
request, #13:

```sh
git fetch origin
git tag -a v0.1.1 -m "LeanBook for Android 0.1.1" \
  "$(gh api repos/abooodbah/leanbook-android/pulls/13 --jq .merge_commit_sha)"
git push origin v0.1.1
gh release create v0.1.1 --repo abooodbah/leanbook-android --verify-tag --prerelease \
  --title "LeanBook for Android 0.1.1" --notes-file docs/releases/v0.1.1.md
gh workflow run release.yml --repo abooodbah/leanbook-android -f tag=v0.1.1
```

The README, the site and `site/validate.mjs` still point at the 0.1.0
release and `LeanBook-0.1.0.apk`, so their links work until 0.1.1 exists.
After the release, point them at v0.1.1 and `LeanBook-0.1.1.apk`.

## Tag and release 0.1.0

This session tries the tag once. If GitHub refuses it (HTTP 403), the owner
runs these from a clone of this repository. The tag goes on the merge
commit of #6:

```sh
git fetch origin
git tag -a v0.1.0 -m "LeanBook for Android 0.1.0" \
  "$(gh api repos/abooodbah/leanbook-android/pulls/6 --jq .merge_commit_sha)"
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
- The swipe test (`PagedViewTest.aSwipeToTheSideTurnsThePage`) failed in 3 of 18 emulator jobs in #5, and once more in #6: the first swipe after the long chapter opened did not turn the page. The log added in #5 showed, in #6, that no touch event reached the chapter or the page around it. Since #6 each gesture in the tests waits until the WebView has drawn the page. Whether a person can lose a swipe the same way, on a slow phone right after a book opens, is not known.

## Measured numbers

All from an API 34 emulator in GitHub Actions (x86_64, software GPU), not a
phone. LeanDoc for Android 0.4.0 is built from its tag in the same job.

Bookmarks, Russian and the faster Find against main (`3518e8b`), in turns on
one emulator (`scripts/compare.py`, 24 rounds, 9 for the memory). "Again" is
main built a second time, so its change is the noise. The brackets hold the
95% range. Run
https://github.com/abooodbah/leanbook-android/actions/runs/52723081117.

| | Main | This | Change | Again |
| --- | --- | --- | --- | --- |
| Small book drawn (ms) | 3,260 | 3,066 | -6.0% (-13.4 to -1.5) | -0.9% (-9.4 to +8.3) |
| Biggest book drawn (ms) | 3,454 | 3,348 | -3.1% (-5.3 to +2.1) | -2.4% (-5.1 to +3.7) |
| Find with no match, 1,000-page book, core alone (ms) | 66.5 | 23.8 | -64.2% (-64.4 to -63.8) | +0.6% (0.0 to +1.3) |
| PSS with the biggest book, app and renderer (MiB) | 135.7 | 135.9 | +0.1% (-1.1 to +0.5) | +0.5% (-0.8 to +1.3) |

Only Find is faster. The small book's -6.0% did not hold: the same comparison
of the finished branch gave +1.3% (-8.0 to +15.8), the biggest book -1.9%
(-4.9 to +3.8), Find -64.3% and the memory 0.0%
(https://github.com/abooodbah/leanbook-android/actions/runs/52730638289).
Giving the page its first messages in a script, so that the first chapter
did not wait for the message port, was tried and taken out: the small book
was drawn 6.7% sooner (-15.8 to +7.6) with it, no better than without
(https://github.com/abooodbah/leanbook-android/actions/runs/52723127577).

Version 0.1.1 (one-row buttons, floating Contents button). Same job, API 34
emulator. The 0.1.0 code was measured twice, in runs
https://github.com/abooodbah/leanbook-android/actions/runs/50572805658 and
https://github.com/abooodbah/leanbook-android/actions/runs/50603640659; the
0.1.1 code in https://github.com/abooodbah/leanbook-android/actions/runs/50609707035.
Medians with the range from 18 cold starts per app.

| | 0.1.0, run 1 | 0.1.0, run 2 | 0.1.1 |
| --- | --- | --- | --- |
| Installed from the bundle, arm64-v8a (bytes) | 746,550 | 746,550 | 748,418 |
| Installed from the bundle, armeabi-v7a (bytes) | 542,604 | 542,604 | 544,472 |
| Installed from the bundle, x86_64 (bytes) | 758,747 | 758,747 | 760,615 |
| First frame, small file (ms) | 186 (74 to 343) | 171 (76 to 346) | 134 (35 to 282) |
| Drawn, small file (ms) | 2,091 (1,821 to 2,476) | 2,163 (626 to 2,429) | 2,121 (657 to 2,634) |
| Drawn, biggest file (ms) | 2,625 (2,612 to 2,638) | 2,376 (2,191 to 2,562) | 2,645 (2,508 to 2,783) |

Each ABI is 1,868 bytes larger. The small file was drawn in 2,121 ms in
0.1.1, between the 2,091 and 2,163 ms of the two runs of 0.1.0, so no change
in start time is measured. The biggest file took 2,645 ms, against 2,625
and 2,376 ms.

Version 0.1.0, run https://github.com/abooodbah/leanbook-android/actions/runs/50482215596
(`feedd65`, the version commit of #6). Medians with the range, from 18
cold starts per app in 6 rounds, the order flipped each round; times have
the empty app's first frame (765 ms) taken off.

| | LeanBook | LeanDoc for Android 0.4.0 |
| --- | --- | --- |
| Installed from the bundle, arm64-v8a (bytes) | 746,550 | 1,016,579 |
| Installed from the bundle, armeabi-v7a (bytes) | 542,604 | 826,945 |
| Installed from the bundle, x86_64 (bytes) | 758,747 | 1,046,296 |
| First frame, small file (ms) | 270 (143 to 364) | 327 (224 to 416) |
| Drawn, small file (ms) | 2,597 (597 to 3,125) | 1,992 (855 to 2,178) |
| Drawn, biggest file (ms, 2 starts) | 3,771 (3,591 to 3,951) | 4,925 (3,085 to 6,766) |
| PSS with the biggest file, app and renderer (KB, 2 starts) | 172,987 (143,840 to 202,135) | 247,357 (212,506 to 282,208) |
| Scrolling the long file: frames, janky, 90th percentile | 86, 81 (94%), 117 ms | 87, 80 (92%), 150 ms |

Drawn is 605 ms later than LeanDoc at the median (+30%). The empty app's
first frame was 765 ms here against 455 ms in step 3, so the emulator was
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
