package io.github.abooodbah.leanbook

import androidx.test.ext.junit.runners.AndroidJUnit4
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith

/**
 * Find in the Contents sheet, and the settings sheet (docs/SPEC.md
 * section 5): the desktop's settings, kept in the app's preferences under
 * the desktop's names.
 */
@RunWith(AndroidJUnit4::class)
class SettingsTest {
    @Before
    fun startClean() = Reader.forgetEverything()

    @Test
    fun findInTheContentsSheetGoesToAResult() {
        Reader.open("small.epub").use { scenario ->
            Reader.waitForBook(scenario)
            Reader.click(scenario, "#contentsButton")
            Reader.waitFor(scenario, "!document.getElementById('contentsSheet').hidden")
            Reader.waitFor(scenario, "document.getElementById('contentsSheet').contains(document.getElementById('findForm'))")
            Reader.js(
                scenario,
                "(function(){var i=document.getElementById('findInput');i.value='lantern';" +
                    "document.getElementById('findForm').dispatchEvent(new Event('submit',{cancelable:true}));})()",
            )
            Reader.waitFor(scenario, "document.querySelectorAll('#findList .find-hit').length > 1")
            val hits = (Reader.js(scenario, "document.querySelectorAll('#findList .find-hit').length") as Number).toInt()
            Reader.js(scenario, "document.querySelectorAll('#findList .find-hit')[$hits - 1].click()")
            Reader.waitFor(scenario, "document.getElementById('contentsSheet').hidden")
            Reader.waitFor(scenario, "document.getElementById('readerPane').dataset.spine === document.documentElement.dataset.findSpine")
            Reader.waitForBook(scenario)
            assertTrue(Reader.chapterText(scenario).lowercase().contains("lantern"))
        }
    }

    @Test
    fun theSettingsRiseFromTheBottom() {
        Reader.open("small.epub").use { scenario ->
            Reader.waitForBook(scenario)
            Reader.openSettings(scenario)
            val box = Reader.js(
                scenario,
                "(function(){var b=document.getElementById('settingsPanel').getBoundingClientRect();" +
                    "return [Math.round(b.left), Math.round(innerWidth - b.right), Math.round(innerHeight - b.bottom)].join(',')})()",
            )
            assertEquals("0,0,0", box)
            // The keyboard shortcut list stays on the desktop.
            assertEquals(false, Reader.js(scenario, "!!document.getElementById('shortcutList').getClientRects().length"))
            // The app's version is at the end.
            Reader.waitFor(scenario, "!document.getElementById('settingsVersion').hidden")
            val version = Reader.context.packageManager.getPackageInfo(Reader.context.packageName, 0).versionName!!
            assertTrue(Reader.text(scenario, "#settingsVersion").orEmpty().contains(version))
        }
    }

    @Test
    fun textSettingsAreKeptUnderTheDesktopsNames() {
        Reader.open("small.epub").use { scenario ->
            Reader.waitForBook(scenario)
            Reader.openSettings(scenario)
            Reader.click(scenario, "#textLarger")
            Reader.waitForSetting("TextSize", "110")
            Reader.js(scenario, "(function(){var s=document.getElementById('lineSpacing');s.value='1.8';" +
                "s.dispatchEvent(new Event('change',{bubbles:true}));})()")
            Reader.waitForSetting("LineSpacing", "1.8")
            Reader.chooseReading(scenario, "pageWidth", "narrow")
            Reader.waitForSetting("PageWidth", "narrow")
            Reader.chooseReading(scenario, "font", "serif")
            Reader.waitForSetting("Font", "serif")
            Reader.chooseReading(scenario, "view", "paged")
            Reader.waitForSetting("View", "paged")
            Reader.chooseReading(scenario, "columns", "2")
            Reader.waitForSetting("Columns", "2")
        }
        Reader.open("small.epub").use { scenario ->
            Reader.waitForBook(scenario)
            Reader.waitFor(scenario, "document.getElementById('textSizeValue').textContent.indexOf('110') === 0")
            assertEquals("1.8", Reader.js(scenario, "document.getElementById('lineSpacing').value"))
            assertEquals("paged", Reader.js(scenario, "document.getElementById('readerPane').dataset.view"))
            for ((name, value) in listOf("pageWidth" to "narrow", "font" to "serif", "view" to "paged", "columns" to "2")) {
                assertEquals(
                    name,
                    "true",
                    Reader.js(scenario, "document.querySelector(\"[data-reading='$name'][data-value='$value']\").getAttribute('aria-pressed')"),
                )
            }
        }
    }

    @Test
    fun eachThemeIsKeptAndColoursTheBars() {
        Reader.open("small.epub").use { scenario ->
            Reader.waitForBook(scenario)
            Reader.openSettings(scenario)
            for (theme in listOf("light", "dark", "dim", "dusk")) {
                Reader.click(scenario, "input[name='settings-theme'][value='$theme']")
                Reader.waitForSetting("Theme", theme)
                Reader.waitFor(scenario, "document.documentElement.dataset.theme === '$theme'")
                val expected = Themes.colors(theme, systemIsDark = false).surface
                Reader.waitUntil("the bars in $theme") {
                    Reader.onActivity(scenario) { it.window.statusBarColor == expected && it.window.navigationBarColor == expected }
                }
            }
        }
        Reader.open("small.epub").use { scenario ->
            Reader.waitForBook(scenario)
            assertEquals("dusk", Reader.js(scenario, "document.documentElement.dataset.theme"))
            assertEquals(Themes.colors("dusk", false).surface, Reader.onActivity(scenario) { it.window.statusBarColor })
        }
    }

    @Test
    fun aLanguageChoiceRelabelsThePageAndIsKept() {
        Reader.open("small.epub").use { scenario ->
            Reader.waitForBook(scenario)
            Reader.openSettings(scenario)
            Reader.click(scenario, "input[name='settings-language'][value='ja']")
            Reader.waitForSetting("Language", "ja")
            Reader.waitFor(scenario, "document.documentElement.lang === 'ja'")
            assertEquals("設定", Reader.text(scenario, "#settingsTitle"))
            // The Contents button and sheet take the desktop's Japanese words.
            assertEquals("目次", Reader.js(scenario, "document.getElementById('contentsButton').getAttribute('aria-label')"))
        }
        Reader.open("small.epub").use { scenario ->
            Reader.waitForBook(scenario)
            assertEquals("ja", Reader.js(scenario, "document.documentElement.lang"))
            assertTrue(Reader.onActivity(scenario) { it.webViewForTest!!.url.orEmpty() }.endsWith("lang=ja"))
        }
    }
}
