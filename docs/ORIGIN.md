# Where the files came from

LeanBook for Android was started from two repositories by the same author.
Nothing in this repository was copied from desktop `main`.

| Source | Ref | Commit |
| --- | --- | --- |
| Desktop LeanBook, `abooodbah/leanbook` | no `v0.1.0` tag yet, so the commit 0.1.0 will be tagged on | `be1a1de7d0e1d788f47f7a22b53768ff41faa788` |
| LeanDoc for Android, `abooodbah/leandoc-android` (the app skeleton) | tag `v0.4.0` | `b43656a137c78c38978fdba57329e5751b9f5eaf` |

## From desktop LeanBook (be1a1de)

These files are copied unchanged by `scripts/update-core.sh` and pinned by
`third_party/desktop-files.sha256`, whose first line names the desktop
commit. `DesktopFilesTest` fails when a copied file differs from its sum.

| Here | Desktop |
| --- | --- |
| `app/src/main/assets/reader/text.js` | `assets/text.js` |
| `app/src/main/cpp/core/` | `src/core/*.cpp`, `*.h` |
| `app/src/main/cpp/core/HostText.inc` | written by the desktop's `scripts/host-text.mjs` |
| `app/src/main/cpp/miniz/`, `app/src/main/cpp/pugixml/` | `third_party/miniz/`, `third_party/pugixml/`, with their licence files |
| `native-tests/desktop/core/` | `tests/core/` (`CoreTests.cpp`, `ServeTests.cpp`, `FindTests.cpp`, `FuzzOpen.cpp`, `TestZip.*`) |
| `native-tests/desktop/hosts/HostLogicTests.cpp`, `native-tests/desktop/windows/WebViewStart.h` | `tests/hosts/HostLogicTests.cpp` and `src/windows/WebViewStart.h`, which it includes |
| `native-tests/desktop/fixtures/` | `tests/fixtures/make_books.py`, `check_books.py`, `find-cases.txt` |
| `native-tests/desktop/inspect/main.cpp` | `tools/inspect/main.cpp`, used by `check_books.py` |
| `app/src/main/res/drawable/ic_launcher_foreground.xml` | drawn from `brand/leanbook-mark.svg`, without its dark square, scaled into the adaptive icon's safe zone |
| `app/src/main/res/values-zh-rCN/strings.xml`, `values-ja/strings.xml` | sentences of `assets/text.js`, word for word (`AppStringsTest`) |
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
| `app/src/main/kotlin/.../MainActivity.kt` | written for LeanBook; the file picker code follows `MainActivity.kt` |
| `app/src/main/res/values*/themes.xml`, `colors.xml`, `language.xml`, `mipmap-anydpi/ic_launcher.xml` | the same files |
| `app/src/test/.../ThemesTest.kt`, `ManifestTest.kt`, `AppStringsTest.kt` | the same tests, for LeanBook's manifest and strings |
| `app/src/androidTest/.../LaunchTest.kt` | `LaunchTest.kt`, for the empty screen |
| `baseline/` | `baseline/` |
| `scripts/ci-summary.py`, `mutations.py`, `check-apk-extras.sh`, `apk-contents.py` | the same scripts |
| `scripts/check-native-exports.sh`, `native-sizes.sh` | the same scripts, for `libleanbook.so` |
| `app/src/main/cpp/CMakeLists.txt`, `exports.map`, `leanbook_jni.cpp` | the same files' build flags and export list; the JNI functions are LeanBook's |
| `.github/workflows/ci.yml`, `mutations.yml` | the same workflows |

## Bringing in a later desktop release

1. Check out the desktop release tag in a separate folder.
2. Run `scripts/update-core.sh /path/to/that/checkout`.
3. Update the table above and the commit at the top, then run the tests.
