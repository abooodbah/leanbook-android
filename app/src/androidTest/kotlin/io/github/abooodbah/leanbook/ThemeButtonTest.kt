package io.github.abooodbah.leanbook

import androidx.test.core.app.ActivityScenario
import androidx.test.ext.junit.runners.AndroidJUnit4
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith

@RunWith(AndroidJUnit4::class)
class ThemeButtonTest {
    @Before
    fun startClean() = Reader.forgetEverything()

    @Test
    fun theThemeButtonShowsInThePhoneBar() = open { scenario ->
        assertEquals("", Reader.js(scenario, barProblems()))
        resize(scenario, 760)
        assertEquals("at the phone width limit", "", Reader.js(scenario, barProblems()))
    }

    @Test
    fun theThemeButtonStepsThroughTheFiveThemes() = open { scenario ->
        // System can set data-theme to light or dark when the page and Android disagree.
        val system = Reader.js(scenario, THEME)
        val colour = Reader.js(scenario, "matchMedia('(prefers-color-scheme: dark)').matches ? 'dark' : 'light'")
        assertTrue("unexpected System theme $system", system == null || system == colour)
        assertEquals("system", Reader.js(scenario, SWATCH))
        for (theme in listOf("light", "dark", "dim", "dusk", "system")) {
            tapTheme(scenario, theme)
            assertEquals(theme, Reader.js(scenario, SWATCH))
            assertEquals("page in $theme", if (theme == "system") system else theme, Reader.js(scenario, THEME))
        }
    }

    @Test
    fun theThemeChoiceSurvivesARestart() = open { scenario ->
        tapTheme(scenario, "light")
        tapTheme(scenario, "dark")
        scenario.recreate()
        Reader.waitForBook(scenario)
        assertEquals("dark", Reader.js(scenario, THEME))
        assertEquals("dark", Reader.js(scenario, SWATCH))
    }

    @Test
    fun theSettingsSheetShowsTheButtonsChoice() = open { scenario ->
        val choice = "document.querySelector('#settingsPanel input[name=settings-theme]:checked').value"
        tapTheme(scenario, "light")
        Reader.openSettings(scenario)
        assertEquals("light", Reader.js(scenario, choice))
        tapTheme(scenario, "dark")
        assertEquals(false, Reader.js(scenario, "document.getElementById('settingsPanel').hidden"))
        assertEquals("dark", Reader.js(scenario, choice))
    }

    @Test
    fun theTitleStillFitsOnOneLine() {
        for (language in listOf("en", "zh-CN", "ja")) {
            Reader.prefs().edit().putString("Language", language).commit()
            open { scenario ->
                assertEquals(language, Reader.js(scenario, "document.documentElement.lang"))
                // Make the title long enough to need the whole space beside the buttons.
                Reader.js(scenario, "document.getElementById('fileName').textContent = 'The Lantern Keeper '.repeat(6)")
                for (zoom in listOf(100, 200)) {
                    resize(scenario, 320, zoom)
                    val label = "$language at 320 dp and $zoom%"
                    assertEquals(label, "", Reader.js(scenario, barProblems()))
                    assertEquals(label, true, Reader.js(scenario, TITLE_FITS))
                }
            }
        }
    }

    @Test
    fun theButtonHasItsSpokenName() {
        Reader.prefs().edit().putString("Language", "en").commit()
        open { scenario ->
            val name = "document.getElementById('themeButton').getAttribute('aria-label')"
            val system = Reader.js(scenario, "matchMedia('(prefers-color-scheme: dark)').matches ? 'Dark' : 'Light'")
            assertEquals("Theme: System ($system). Activate to change theme.", Reader.js(scenario, name))
            tapTheme(scenario, "light")
            assertEquals("Theme: Light. Activate to change theme.", Reader.js(scenario, name))
            Reader.openSettings(scenario)
            Reader.click(scenario, "input[name='settings-language'][value='zh-CN']")
            assertEquals("主题：浅色。激活以更换主题。", Reader.js(scenario, name))
            Reader.click(scenario, "input[name='settings-language'][value='ja']")
            assertEquals("テーマ：ライト。実行するとテーマを切り替えます。", Reader.js(scenario, name))
        }
    }

    @Test
    fun theBarMirrorsForARightToLeftBookOnlyOnPhones() = open("arabic-rtl.epub") { scenario ->
        assertEquals("", Reader.js(scenario, barProblems(rtl = true)))
        resize(scenario, 800)
        assertEquals("ltr", Reader.js(scenario, "getComputedStyle(document.querySelector('.topbar')).direction"))
        assertEquals(true, Reader.js(scenario, "document.getElementById('themeLabel').offsetWidth > 0"))
        assertEquals(true, Reader.js(scenario, "document.getElementById('themeSwatch').offsetWidth === 10"))
        resize(scenario, 320)
        assertEquals("", Reader.js(scenario, barProblems(rtl = true)))
        Reader.click(scenario, "#tabStrip .tab-close")
        assertEquals("after closing the book", "", Reader.js(scenario, barProblems()))
    }

    @Test
    fun theBarFollowsARightToLeftInterface() = open { scenario ->
        Reader.js(scenario, "document.documentElement.dir = 'rtl'")
        assertEquals("", Reader.js(scenario, barProblems(rtl = true)))
    }

    private fun open(book: String = "small.epub", check: (ActivityScenario<MainActivity>) -> Unit) =
        Reader.open(book).use { scenario ->
            Reader.waitForBook(scenario)
            assertTrue("expected a phone", Reader.js(scenario, "matchMedia('(max-width: 760px)').matches") == true)
            check(scenario)
        }

    private fun resize(scenario: ActivityScenario<MainActivity>, dp: Int, zoom: Int = 100) {
        scenario.onActivity { activity ->
            val view = activity.webViewForTest!!
            view.layoutParams = view.layoutParams.apply {
                width = (dp * activity.resources.displayMetrics.density).toInt()
            }
            view.settings.textZoom = zoom
        }
        Reader.waitFor(scenario, "Math.abs(document.documentElement.clientWidth - $dp) <= 1")
        Reader.waitForDrawn(scenario)
    }

    // A scripted click would work even when the button is hidden.
    private fun tapTheme(scenario: ActivityScenario<MainActivity>, expected: String) {
        val centre = Reader.js(scenario, """(function () {
            var button = document.getElementById('themeButton');
            var r = button.getBoundingClientRect();
            var x = (r.left + r.right) / 2, y = (r.top + r.bottom) / 2;
            if (!button.contains(document.elementFromPoint(x, y))) return '';
            return [x / innerWidth, y / innerHeight].join(',');
        })()""") as String
        assertTrue("the theme button cannot be tapped", centre.isNotEmpty())
        val (x, y) = centre.split(',').map { it.toFloat() }
        Reader.tap(scenario, x, y)
        Reader.waitForSetting("Theme", expected)
    }

    private companion object {
        const val THEME = "document.documentElement.getAttribute('data-theme')"
        const val SWATCH = "document.getElementById('themeSwatch').dataset.swatch"

        const val TITLE_FITS = """(function () {
            var title = document.getElementById('fileName');
            var style = getComputedStyle(title);
            var room = document.querySelector('.identity').clientWidth;
            return title.clientWidth >= room - 1 && title.scrollWidth > title.clientWidth &&
              style.whiteSpace === 'nowrap' && style.overflow === 'hidden' && style.textOverflow === 'ellipsis';
        })()"""

        fun barProblems(rtl: Boolean = false) = """(function () {
            var bar = document.querySelector('.topbar');
            var box = bar.getBoundingClientRect();
            var ids = ['fileName', 'themeButton', 'settingsButton', 'openButton'];
            var previous;
            for (var i = 0; i < ids.length; i++) {
              var node = document.getElementById(ids[i]);
              if (!bar.contains(node)) return ids[i] + ' is outside the bar';
              var r = node.getBoundingClientRect();
              if (!r.width || !r.height || getComputedStyle(node).visibility !== 'visible') return node.id + ' is hidden';
              if (r.left < 0 || r.right > innerWidth + 0.5 || r.left < box.left || r.right > box.right ||
                  r.top < box.top || r.bottom > box.bottom) return node.id + ' is out of bounds';
              if (Math.abs(r.top + r.bottom - box.top - box.bottom) > 2) return node.id + ' is on another line';
              if (i && (r.width < 40 || r.height < 40)) return node.id + ' is too small';
              if (previous && ($rtl ? r.right > previous.left : r.left < previous.right)) return node.id + ' is out of order';
              previous = r;
            }
            var button = document.getElementById('themeButton').getBoundingClientRect();
            var swatch = document.getElementById('themeSwatch');
            var dot = swatch.getBoundingClientRect();
            var icon = document.querySelector('#settingsButton svg').getBoundingClientRect();
            if (icon.width < 16 || icon.height < 16) return 'Settings icon is squeezed';
            if (button.width !== 40 || button.height !== 40) return 'wrong theme button size';
            if (document.getElementById('themeLabel').getClientRects().length) return 'visible theme label';
            if (getComputedStyle(swatch).visibility !== 'visible') return 'hidden dot';
            if (dot.width !== 14 || dot.height !== 14) return 'wrong dot size';
            if (Math.abs(dot.left - button.left - 13) > 0.5 || Math.abs(dot.top - button.top - 13) > 0.5)
              return 'dot is off centre';
            return '';
        })()"""
    }
}
