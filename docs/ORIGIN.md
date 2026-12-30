# Where the files came from

LeanBook for Android was started from two repositories by the same author.
Nothing in this repository was copied from desktop `main`.

| Source | Ref | Commit |
| --- | --- | --- |
| Desktop LeanBook, `abooodbah/leanbook` | no tag yet, the commit with bookmarks after `v0.2.0` | `3af074b4672e95183fa3b4f90339b39a65c9e754` |
| LeanDoc for Android, `abooodbah/leandoc-android` (the app skeleton) | tag `v0.4.0` | `b43656a137c78c38978fdba57329e5751b9f5eaf` |

## From desktop LeanBook (3af074b)

These files are copied unchanged by `scripts/update-core.sh` and pinned by
`third_party/desktop-files.sha256`, whose first line names the desktop
commit. `DesktopFilesTest` fails when a copied file differs from its sum.

| Here | Desktop |
| --- | --- |
| `app/src/main/assets/reader/text.js`, `reader.css`, `reader.js`, `find.js` | `assets/` |
| `app/src/main/assets/reader/reader.html` | `assets/reader.html`, with three lines added: `android.css`, `android-host.js` and `android-start.js`. The sums file records the desktop's own file before the change, and `ReaderAssetsTest` checks that only those three lines differ |
| `app/src/main/assets/reader/fonts/` | the five IBM Plex `.woff2` files the desktop installs from `@fontsource` 5.3.0 (`npm ci`) |
| `app/src/main/assets/THIRD_PARTY_NOTICES.md` | a copy of this repository's `THIRD_PARTY_NOTICES.md`, so the notices ship in the app |
| `app/src/main/cpp/core/` | `src/core/*.cpp`, `*.h` |
| `app/src/main/cpp/core/HostText.inc` | written by the desktop's `scripts/host-text.mjs` |
| `app/src/main/cpp/miniz/`, `app/src/main/cpp/pugixml/` | `third_party/miniz/`, `third_party/pugixml/`, with their licence files |
| `native-tests/desktop/core/` | `tests/core/` (`CoreTests.cpp`, `BookmarkTests.cpp`, `ServeTests.cpp`, `FindTests.cpp`, `FuzzOpen.cpp`, `TestZip.*`) |
| `native-tests/desktop/hosts/HostLogicTests.cpp`, `native-tests/desktop/windows/WebViewStart.h` | `tests/hosts/HostLogicTests.cpp` and `src/windows/WebViewStart.h`, which it includes |
| `native-tests/desktop/fixtures/` | `tests/fixtures/make_books.py`, `check_books.py`, `find-cases.txt` |
| `native-tests/desktop/inspect/main.cpp` | `tools/inspect/main.cpp`, used by `check_books.py` |
| `app/src/main/res/drawable/ic_launcher_foreground.xml` | drawn from `brand/leanbook-mark.svg`, without its dark square, scaled into the adaptive icon's safe zone |
| `app/src/main/res/values-zh-rCN/strings.xml`, `values-ja/strings.xml`, `values-ru/strings.xml` | sentences of `assets/text.js`, word for word (`AppStringsTest`) |
| `THIRD_PARTY_NOTICES.md` | `THIRD_PARTY_NOTICES.md`, without the Windows and Linux package components |

## From LeanDoc for Android (v0.4.0)

Copied, then renamed in full: package `io.github.abooodbah.leanbook`, app
name LeanBook, LeanBook's own strings, icon and settings. `NamesTest` fails
when a file outside this list of records still carries the other app's name.

| Here | LeanDoc for Android |
| --- | --- |
| `build.gradle.kts`, `settings.gradle.kts`, `gradle.properties`, `gradle/wrapper/`, `gradlew`, `gradlew.bat`, `.gitignore` | the same files |
| `app/build.gradle.kts` | the same file; the NDK settings follow LeanDoc's, the CMake file is LeanBook's |
| `app/src/main/AndroidManifest.xml` | the same file, without the Word intent filters |
| `app/src/main/kotlin/.../Themes.kt` | `Themes.kt` |
| `app/src/main/kotlin/.../MainActivity.kt` | written for LeanBook; its structure follows `MainActivity.kt`: the file picker, the request routing, the message port, the render process recovery and back |
| `app/src/main/assets/reader/android-host.js`, `android.css` | written for LeanBook, on the pattern of LeanDoc's `android-host.js` and `android.css`: the message bridge, the system dark mode, sheets and back |
| `scripts/measure.sh` | written for LeanBook, on the pattern of LeanDoc's measurement script; it measures both apps in turn |
| `app/src/main/res/values*/themes.xml`, `colors.xml`, `language.xml`, `mipmap-anydpi/ic_launcher.xml` | the same files |
| `app/src/test/.../ThemesTest.kt`, `ManifestTest.kt`, `AppStringsTest.kt` | the same tests, for LeanBook's manifest and strings |
| `app/src/androidTest/.../LaunchTest.kt` | `LaunchTest.kt`, for the empty screen |
| `baseline/` | `baseline/` |
| `scripts/ci-summary.py`, `mutations.py`, `check-apk-extras.sh`, `apk-contents.py` | the same scripts |
| `scripts/check-native-exports.sh`, `native-sizes.sh` | the same scripts, for `libleanbook.so` |
| `app/src/main/cpp/CMakeLists.txt`, `exports.map`, `leanbook_jni.cpp` | the same files' build flags and export list; the JNI functions are LeanBook's |
| `.github/workflows/ci.yml`, `mutations.yml` | the same workflows |
| `scripts/check-store-graphics.py`, `scripts/test_check_store_graphics.py` | the same scripts, unchanged |
| `scripts/fetch-screenshots.sh` | the same script |
| `.github/workflows/release.yml`, `play-bundle.yml` | the same workflows, for LeanBook's file names, without the phone test files |
| `tools/store-graphics/make.py` | the same script, drawing with headless Chrome instead of Playwright, and making four screenshots' copies |
| `scripts/screenshots.sh` | written for LeanBook, on the pattern of LeanDoc's screenshot capture in CI |
| `site/styles.css` | the same file, with four screenshots in a row and a status line |
| `site/index.html`, `site/validate.mjs`, `site/README.md`, `store/*.md`, `store/*.txt` | written for LeanBook, on the pattern of LeanDoc's site and store files |

## Bringing in a later desktop release

1. Check out the desktop release tag in a separate folder.
2. Run `scripts/update-core.sh /path/to/that/checkout`.
3. Update the table above and the commit at the top, then run the tests.
