package io.github.abooodbah.leanbook

import android.os.SystemClock
import androidx.test.core.app.ActivityScenario
import androidx.test.ext.junit.runners.AndroidJUnit4
import org.junit.Assert.assertEquals
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith

/**
 * The paged view on a phone (docs/SPEC.md section 5): a page is one screen,
 * and a swipe to the side or a tap in the outer fifth of the screen turns
 * it. Pages run the way the book reads, as the desktop's arrow keys do.
 */
@RunWith(AndroidJUnit4::class)
class PagedViewTest {
    @Before
    fun startClean() = Reader.forgetEverything()

    @Test
    fun aSwipeToTheSideTurnsThePage() {
        openPaged("thousand-pages.epub").use { scenario ->
            Reader.swipeSideways(scenario, leftward = true)
            waitForPage(scenario, 1)
            Reader.swipeSideways(scenario, leftward = false)
            waitForPage(scenario, 0)
        }
    }

    @Test
    fun aTapInTheOuterFifthTurnsThePage() {
        openPaged("thousand-pages.epub").use { scenario ->
            Reader.tap(scenario, 0.92f)
            waitForPage(scenario, 1)
            Reader.tap(scenario, 0.08f)
            waitForPage(scenario, 0)
            // The middle of the page is for reading, selecting and links.
            Reader.tap(scenario, 0.5f)
            SystemClock.sleep(1000)
            assertEquals(0, Reader.page(scenario).first)
        }
    }

    @Test
    fun aRightToLeftBookTurnsTheOtherWay() {
        // Large text, so the short Arabic chapter has more than one page.
        Reader.prefs().edit().putString("TextSize", "200").commit()
        openPaged("arabic-rtl.epub").use { scenario ->
            Reader.swipeSideways(scenario, leftward = false)
            waitForPage(scenario, 1)
            Reader.tap(scenario, 0.92f)
            waitForPage(scenario, 0)
            Reader.tap(scenario, 0.08f)
            waitForPage(scenario, 1)
        }
    }

    @Test
    fun theScrollingViewIsLeftToTheFinger() {
        Reader.open("thousand-pages.epub").use { scenario ->
            Reader.waitForBook(scenario)
            val top = "document.getElementById('docScroller').scrollTop"
            Reader.tap(scenario, 0.92f)
            Reader.swipeSideways(scenario, leftward = true)
            SystemClock.sleep(1000)
            assertEquals(0L, (Reader.js(scenario, top) as Number).toLong())
            assertEquals(0, Reader.chapterLines(scenario).count { !it.endsWith(" open") && !it.endsWith(" place") })
        }
    }

    private fun openPaged(name: String): ActivityScenario<MainActivity> {
        Reader.prefs().edit().putString("View", "paged").commit()
        val scenario = Reader.open(name)
        Reader.waitForBook(scenario)
        Reader.waitFor(scenario, "document.getElementById('readerPane').dataset.view === 'paged' && " +
            "Number(document.getElementById('readerPane').dataset.pages) > 2")
        assertEquals(0, Reader.page(scenario).first)
        return scenario
    }

    private fun waitForPage(scenario: ActivityScenario<MainActivity>, page: Int) =
        Reader.waitFor(scenario, "document.getElementById('readerPane').dataset.page === '$page'")
}
