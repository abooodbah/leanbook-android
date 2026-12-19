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

## In progress

- Step 3, branch `book/reading`, [#3](https://github.com/abooodbah/leanbook-android/pull/3).

## Remaining

Steps 4 to 6.

## Known gaps

- Byte identity with the desktop core is shown on x86_64 only (host and emulator). arm64 needs a real phone.

## Measured numbers

None yet. Every number will come from an emulator in CI, and says so.

## Decisions made

- The repository is public; GitHub's standard runners cost nothing.
- The app origin is the desktop Windows host's `https://app.leanbook.invalid/`
  (`docs/SPEC.md` section 3).
- One book at a time and no recent-files list, as LeanDoc for Android keeps
  none (`docs/SPEC.md` section 5).
