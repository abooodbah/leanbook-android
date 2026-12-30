package io.github.abooodbah.leanbook

import android.annotation.TargetApi
import android.app.LocaleManager
import android.content.Intent
import android.os.Build
import android.os.LocaleList
import android.os.SystemClock
import androidx.test.core.app.ActivityScenario
import androidx.test.ext.junit.runners.AndroidJUnit4
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assume.assumeTrue
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith

/**
 * Simplified Chinese, Japanese and Russian (docs/SPEC.md section 6) on a small
 * phone: at 320 dp every control and label of the reader, the Contents
 * sheet, the settings sheet and the screen with no book is on screen, and
 * none is cut off. The emulators run in English.
 */
@RunWith(AndroidJUnit4::class)
class LanguageTest {
    @Before
    @After
    fun startClean() {
        Reader.forgetEverything()
        if (Build.VERSION.SDK_INT >= 33) setAppLanguage(LocaleList.getEmptyLocaleList())
    }

    @Test
    fun chineseFitsASmallPhone() = fitsASmallPhone("zh-CN")

    @Test
    fun japaneseFitsASmallPhone() = fitsASmallPhone("ja")

    @Test
    fun russianFitsASmallPhone() = fitsASmallPhone("ru")

    @Test
    fun englishFitsASmallPhone() = fitsASmallPhone("en")

    @Test
    fun theSystemSettingFollowsTheAppLanguageAndroidPicks() {
        // Android 13 and later let the user pick a language per app.
        assumeTrue("per-app languages need Android 13", Build.VERSION.SDK_INT >= 33)
        setAppLanguage(LocaleList.forLanguageTags("zh-SG"))
        Reader.open("small.epub").use { scenario ->
            Reader.waitForBook(scenario)
            assertEquals("zh-CN", Reader.js(scenario, "document.documentElement.lang"))
            assertEquals("目录", Reader.js(scenario, "document.getElementById('contentsButton').getAttribute('aria-label')"))
        }
        setAppLanguage(LocaleList.forLanguageTags("ja-JP"))
        Reader.open("small.epub").use { scenario ->
            Reader.waitForBook(scenario)
            assertEquals("ja", Reader.js(scenario, "document.documentElement.lang"))
        }
        setAppLanguage(LocaleList.forLanguageTags("ru-RU"))
        Reader.open("small.epub").use { scenario ->
            Reader.waitForBook(scenario)
            assertEquals("ru", Reader.js(scenario, "document.documentElement.lang"))
            assertEquals("Содержание", Reader.js(scenario, "document.getElementById('contentsButton').getAttribute('aria-label')"))
        }
        setAppLanguage(LocaleList.forLanguageTags("zh-TW"))
        Reader.open("small.epub").use { scenario ->
            Reader.waitForBook(scenario)
            assertEquals("Traditional Chinese keeps English", "en", Reader.js(scenario, "document.documentElement.lang"))
        }
        assertEquals(null, Reader.prefs().getString("Language", null))
    }

    private fun fitsASmallPhone(language: String) {
        Reader.prefs().edit().putString("Language", language).commit()
        for (view in listOf("scroll", "paged")) {
            Reader.prefs().edit().putString("View", view).commit()
            Reader.open("small.epub").use { scenario ->
                Reader.waitForBook(scenario)
                narrowTo320(scenario)
                assertEquals(language, Reader.js(scenario, "document.documentElement.lang"))
                assertEquals("$view view", "", Reader.js(scenario, cutOff(MAIN)))

                Reader.click(scenario, "#contentsButton")
                Reader.waitFor(scenario, "!document.getElementById('contentsSheet').hidden")
                assertEquals("$view view, Contents sheet", "", Reader.js(scenario, cutOff(CONTENTS, "#contentsSheet")))
                Reader.click(scenario, "#addBookmark")
                Reader.waitFor(scenario, "document.querySelectorAll('#bookmarksList li').length >= 1")
                assertEquals("$view view, bookmarks", "", Reader.js(scenario, cutOff(CONTENTS, "#contentsSheet")))
                Reader.click(scenario, "#contentsSheet .android-sheet-close")
                Reader.waitFor(scenario, "document.getElementById('contentsSheet').hidden")

                Reader.openSettings(scenario)
                assertEquals("$view view, settings sheet", "", Reader.js(scenario, cutOff(SHEET, "#settingsPanel")))
                Reader.js(scenario, "document.getElementById('settingsPanel').scrollTop = 1e6")
                SystemClock.sleep(200)
                assertEquals("$view view, settings sheet at its end", "", Reader.js(scenario, cutOff(SHEET, "#settingsPanel")))
            }
        }
        val launcher = Intent(Intent.ACTION_MAIN).setClass(Reader.context, MainActivity::class.java)
        ActivityScenario.launch<MainActivity>(launcher).use { scenario ->
            Reader.waitForEmpty(scenario)
            narrowTo320(scenario)
            assertEquals(language, Reader.js(scenario, "document.documentElement.lang"))
            assertEquals("the screen with no book", "", Reader.js(scenario, cutOff(STATE)))
        }
    }

    private fun narrowTo320(scenario: ActivityScenario<MainActivity>) {
        scenario.onActivity { activity ->
            val view = activity.webViewForTest!!
            view.layoutParams = view.layoutParams.apply {
                width = (320 * activity.resources.displayMetrics.density).toInt()
            }
        }
        Reader.waitFor(scenario, "document.documentElement.clientWidth <= 320")
        SystemClock.sleep(300)
    }

    @TargetApi(33)
    private fun setAppLanguage(locales: LocaleList) {
        val manager = Reader.context.getSystemService(LocaleManager::class.java)
        manager.applicationLocales = locales
        val deadline = SystemClock.uptimeMillis() + 5_000
        while (manager.applicationLocales != locales && SystemClock.uptimeMillis() < deadline) SystemClock.sleep(50)
        Reader.instrumentation.waitForIdleSync()
    }

    private companion object {
        const val MAIN = "#fileName, #fileMeta, #themeButton, #settingsButton, #openButton, #contentsButton, " +
            "#previousChapter, #nextChapter, #previousPage, #nextPage, #chapterPosition"
        const val CONTENTS = "#contentsSheet h2, #contentsSheet .android-sheet-close, #findInput, #contentsList a, " +
            "#showContents, #showBookmarks, #addBookmark, #bookmarksList button, #bookmarksList span"
        const val STATE = "#stateEyebrow, #stateTitle, #stateMessage, #stateOpenButton, " +
            "#fileName, #fileMeta, #themeButton, #settingsButton, #openButton"
        const val SHEET = "#settingsPanel h2, #settingsPanel legend, #settingsPanel label, #settingsPanel label > span, " +
            "#settingsPanel button, #settingsPanel select, #settingsPanel .settings-label, " +
            "#settingsPanel .settings-row-label, #settingsPanel output, #settingsPanel p"

        /**
         * An empty string when every element [selector] finds that is shown
         * lies inside [container] (or the screen) and shows its whole text.
         * A long book title ends in an ellipsis by design, as on the desktop,
         * so only its place is checked.
         */
        fun cutOff(selector: String, container: String? = null) = """(function () {
            var frame = ${if (container == null) "{ left: 0, right: document.documentElement.clientWidth }" else "document.querySelector('$container').getBoundingClientRect()"};
            var left = Math.max(0, frame.left);
            var right = Math.min(document.documentElement.clientWidth, frame.right);
            var problems = [];
            document.querySelectorAll('$selector').forEach(function (node) {
              if (!node.getClientRects().length) return;
              var style = getComputedStyle(node);
              var box = node.getBoundingClientRect();
              if (style.visibility === 'hidden' || box.width <= 1 || box.height <= 1) return;
              var name = (node.id || node.tagName.toLowerCase()) + ' "' + (node.textContent || node.placeholder || '').trim().slice(0, 30) + '"';
              if (box.left < left - 0.5 || box.right > right + 0.5) {
                problems.push(name + ' spans ' + Math.round(box.left) + ' to ' + Math.round(box.right) + ' of ' + Math.round(left) + ' to ' + Math.round(right));
              }
              if (node.id !== 'fileName' && style.display !== 'inline' && node.scrollWidth > node.clientWidth + 1) {
                problems.push(name + ' is cut off: ' + node.scrollWidth + ' wide in ' + node.clientWidth);
              }
            });
            return problems.join('; ');
          })()"""
    }
}
