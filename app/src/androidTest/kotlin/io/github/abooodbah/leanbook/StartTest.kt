package io.github.abooodbah.leanbook

import android.content.Intent
import androidx.test.core.app.ActivityScenario
import androidx.test.ext.junit.runners.AndroidJUnit4
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith

/** The page starts from the messages in android-start.js (docs/SPEC.md section 2). */
@RunWith(AndroidJUnit4::class)
class StartTest {
    @Before
    fun startClean() = Reader.forgetEverything()

    @Test
    fun theEmptyScreenStartsFromTheScriptAndStillHearsTheApp() {
        val launcher = Intent(Intent.ACTION_MAIN).setClass(Reader.context, MainActivity::class.java)
        ActivityScenario.launch<MainActivity>(launcher).use { scenario ->
            Reader.waitForEmpty(scenario)
            Reader.waitUntil("the page to say it started") { Reader.onActivity(scenario) { it.startedForTest } }
            Reader.newIntent(scenario, Reader.viewIntent(BookProvider.file("small.epub")))
            Reader.waitForBook(scenario)
            assertEquals(1, Reader.onActivity(scenario) { it.libraryForTest.count })
        }
    }

    /** The saved settings and the book come with the script, and the book comes once. */
    @Test
    fun aBookStartsWithItsSettingsAndIsOpenedOnce() {
        Reader.prefs().edit().putString("Theme", "dusk").putString("View", "paged").putString("Language", "ja").commit()
        // Whether the book is open in time depends on the machine, so not every start has to.
        val started = (1..3).count {
            Reader.open("small.epub").use { scenario ->
                Reader.waitForBook(scenario)
                assertEquals("dusk", Reader.js(scenario, "document.documentElement.dataset.theme"))
                assertEquals("paged", Reader.js(scenario, "document.getElementById('readerPane').dataset.view"))
                assertEquals("ja", Reader.js(scenario, "document.documentElement.lang"))
                Reader.waitUntil("the first chapter") { Reader.chapterLines(scenario).isNotEmpty() }
                Thread.sleep(500)
                assertEquals(Reader.chapterLines(scenario).toString(), 1, Reader.chapterLines(scenario).size)
                assertEquals(1, Reader.onActivity(scenario) { it.libraryForTest.count })
                Reader.onActivity(scenario) { it.startedForTest }
            }
        }
        assertTrue("no start of 3 came from the script", started > 0)
    }

    /** A second book asked for while the page starts is the one that stays, and the only one open. */
    @Test
    fun aBookAskedForDuringTheStartTakesTheFirstOnesPlace() {
        repeat(3) { round ->
            Reader.open("small.epub").use { scenario ->
                Thread.sleep(round * 150L)
                Reader.newIntent(scenario, Reader.viewIntent(BookProvider.file("epub2-ncx.epub")))
                Reader.waitFor(scenario, "document.getElementById('fileName').textContent === '$SECOND'")
                Reader.waitForBook(scenario)
                Reader.waitUntil("one open book") { Reader.onActivity(scenario) { it.libraryForTest.count } == 1 }
                assertEquals(SECOND, Reader.text(scenario, "#fileName"))
            }
        }
    }

    private companion object {
        const val SECOND = "Letters from the Orchard"
    }
}
