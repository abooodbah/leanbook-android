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
            recordTouches(scenario)
            Reader.swipeSideways(scenario, leftward = true)
            waitForPage(scenario, 1)
            Reader.swipeSideways(scenario, leftward = false)
            waitForPage(scenario, 0)
        }
    }

    /**
     * Keeps a log of the chapter's touch events and the page's arrow keys,
     * which a failed wait for a page prints. The swipe test once failed on
     * a busy emulator with nothing else to go on.
     */
    private fun recordTouches(scenario: ActivityScenario<MainActivity>) {
        Reader.js(
            scenario,
            "(function(){var d=document.getElementById('chapterFrame').contentDocument,log=window.touchLog=[];" +
                "['touchstart','touchmove','touchend','touchcancel'].forEach(function(t){d.addEventListener(t,function(e){" +
                "log.push(t.slice(5)+(e.cancelable?'':'!')+(e.defaultPrevented?'p':'')+'@'+Math.round(e.timeStamp)+" +
                "'/'+Math.round(performance.now()))},true)});" +
                "document.addEventListener('keydown',function(e){log.push(e.key)},true);return 1})()",
        )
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

    /**
     * A tap on the text itself, not the page's margin, in the outer fifth.
     * The desktop turns the page for a click in the margin; on a phone the
     * outer fifth of the screen reaches into the text.
     */
    @Test
    fun aTapOnTheTextNearTheEdgeTurnsThePage() {
        openPaged("thousand-pages.epub").use { scenario ->
            val (left, right) = textEdges(scenario)
            Reader.tap(scenario, right)
            waitForPage(scenario, 1)
            Reader.tap(scenario, left)
            waitForPage(scenario, 0)
        }
    }

    @Test
    fun aRightToLeftBookTurnsTheOtherWay() {
        // Large text, so the short Arabic chapter has more than one page.
        Reader.prefs().edit().putString("TextSize", "200").commit()
        openPaged("arabic-rtl.epub").use { scenario ->
            Reader.swipeSideways(scenario, leftward = false)
            waitForPage(scenario, 1)
            val (left, right) = textEdges(scenario)
            Reader.tap(scenario, right)
            waitForPage(scenario, 0)
            Reader.tap(scenario, left)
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

    /**
     * Points on the chapter's text in the outer fifth on each side, as
     * fractions of the screen's width, checked to be inside the chapter.
     */
    private fun textEdges(scenario: ActivityScenario<MainActivity>): Pair<Float, Float> {
        val edges = Reader.js(
            scenario,
            "(function(){var b=document.getElementById('chapterFrame').getBoundingClientRect(),w=innerWidth;" +
                "var l=Math.max(b.left+6,w*0.05),r=Math.min(b.right-6,w*0.95);" +
                "return (l<w*0.2&&r>w*0.8)?[l/w,r/w].join(','):'frame '+b.left+' to '+b.right+' of '+w})()",
        ) as String
        val parts = edges.split(',')
        assertEquals("the chapter reaches into both outer fifths: $edges", 2, parts.size)
        return parts[0].toFloat() to parts[1].toFloat()
    }

    private fun waitForPage(scenario: ActivityScenario<MainActivity>, page: Int) =
        try {
            Reader.waitFor(scenario, "document.getElementById('readerPane').dataset.page === '$page'")
        } catch (error: AssertionError) {
            val log = Reader.js(
                scenario,
                "(window.touchLog||[]).join(' ')+'; frame x '+" +
                    "document.getElementById('chapterFrame').contentWindow.scrollX+'; hold '+" +
                    "document.getElementById('readerPane').dataset.hold",
            )
            throw AssertionError("${error.message}; touches: $log", error)
        }
}
