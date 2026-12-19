package io.github.abooodbah.leanbook

import androidx.lifecycle.Lifecycle
import androidx.test.core.app.ActivityScenario
import androidx.test.ext.junit.runners.AndroidJUnit4
import java.io.File
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotEquals
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith

/** Reading on a phone: contents, links and back, scrolling and the remembered place (docs/SPEC.md section 5). */
@RunWith(AndroidJUnit4::class)
class ReadingTest {
    @Before
    fun startClean() = Reader.forgetEverything()

    private val sheetOpen = "!document.getElementById('contentsSheet').hidden"

    @Test
    fun theContentsOpenInASheetAndAnEntryGoesThere() {
        Reader.open("small.epub").use { scenario ->
            Reader.waitForBook(scenario)
            // A phone: the desktop pane is hidden and the Contents button shows.
            assertEquals(true, Reader.js(scenario, "window.innerWidth <= 760"))
            assertEquals(true, Reader.js(scenario, "document.getElementById('contentsButton').getClientRects().length > 0"))
            Reader.click(scenario, "#contentsButton")
            Reader.waitFor(scenario, sheetOpen)
            assertEquals(true, Reader.js(scenario, "document.getElementById('contentsSheet').contains(document.getElementById('contentsList'))"))
            assertEquals(true, Reader.js(scenario, "document.getElementById('contentsList').getClientRects().length > 0"))
            val entries = (Reader.js(scenario, "document.querySelectorAll('#contentsList a[data-spine]').length") as Number).toInt()
            assertTrue("entries: $entries", entries >= 3)
            Reader.click(scenario, "#contentsList li:last-child a[data-spine]")
            Reader.waitFor(scenario, "!($sheetOpen)")
            Reader.waitUntil("the contents entry") { Reader.chapterLines(scenario).any { it.endsWith(" contents") } }
            Reader.waitForBook(scenario)
            assertTrue(Reader.chapterText(scenario).contains("Notes"))
        }
    }

    /** Back closes the sheet first, then goes back after a link and a contents entry, then leaves. */
    @Test
    fun backClosesTheSheetThenGoesBackThenLeaves() {
        val scenario = Reader.open("small.epub")
        Reader.waitForBook(scenario)
        val start = Reader.spine(scenario)
        Reader.click(scenario, "#contentsButton")
        Reader.waitFor(scenario, sheetOpen)
        Reader.back(scenario)
        Reader.waitFor(scenario, "!($sheetOpen)")
        assertEquals(Lifecycle.State.RESUMED, scenario.state)

        // The notes chapter links back to the first chapter, as a footnote does.
        Reader.js(scenario, "document.querySelector('#contentsList li:last-child a[data-spine]').click()")
        Reader.waitUntil("the notes") { Reader.chapterLines(scenario).any { it.endsWith(" contents") } }
        Reader.waitForBook(scenario)
        val notes = Reader.spine(scenario)
        Reader.clickInChapter(scenario, "a[data-leanbook-link='internal']")
        Reader.waitUntil("the link") { Reader.chapterLines(scenario).any { it.endsWith(" link") } }
        Reader.waitForBook(scenario)
        assertNotEquals(notes, Reader.spine(scenario))
        assertTrue(Reader.chapterText(scenario).isNotBlank())

        Reader.back(scenario)
        Reader.waitForChapterLine(scenario, "LEANBOOK_CHAPTER $notes back")
        Reader.waitForBook(scenario)
        assertEquals(notes, Reader.spine(scenario))
        assertEquals(Lifecycle.State.RESUMED, scenario.state)

        // The contents entry was a jump too, so back goes to where the book opened.
        Reader.back(scenario)
        Reader.waitForChapterLine(scenario, "LEANBOOK_CHAPTER $start back")
        Reader.waitForBook(scenario)
        assertEquals(Lifecycle.State.RESUMED, scenario.state)

        Reader.back(scenario)
        Reader.waitUntil("the app to leave", state = { scenario.state.toString() }) {
            scenario.state == Lifecycle.State.DESTROYED
        }
        scenario.close()
    }

    @Test
    fun aSwipeScrollsTheChapter() {
        Reader.open("thousand-pages.epub").use { scenario ->
            Reader.waitForBook(scenario)
            val top = "document.getElementById('docScroller').scrollTop"
            assertEquals(0L, (Reader.js(scenario, top) as Number).toLong())
            Reader.swipeUp(scenario)
            Reader.waitFor(scenario, "$top > 100")
        }
    }

    /** The place is saved by the book's key and the book opens there again, even from a pipe. */
    @Test
    fun theBookOpensWhereTheReaderStopped() {
        val places = File(Reader.context.noBackupFilesDir, MainActivity.PLACES_FILE)
        var spine = -1
        Reader.open("thousand-pages.epub").use { scenario ->
            Reader.waitForBook(scenario)
            repeat(3) {
                Reader.click(scenario, "#nextChapter")
                Reader.waitForBook(scenario)
            }
            spine = Reader.spine(scenario)
            // Scrolled by hand, as a reader does: a script's scroll can land
            // before the chapter has settled, and the page then keeps its start.
            Reader.swipeUp(scenario)
            Reader.waitFor(scenario, "document.getElementById('docScroller').scrollTop > 100")
            // The page keeps the place a moment after the view stops moving.
            Reader.waitFor(scenario, "/^v1;\\d+;[0-9\\/]+;\\d+$/.test(document.getElementById('readerPane').dataset.place || '')")
            Reader.waitUntil("the saved place", state = { if (places.isFile) places.readText() else "no file" }) {
                placesHas(places, spine)
            }
        }
        Reader.openPipe("thousand-pages.epub").use { scenario ->
            Reader.waitForBook(scenario)
            Reader.waitForChapterLine(scenario, "LEANBOOK_CHAPTER $spine place")
            assertEquals(spine, Reader.spine(scenario))
            Reader.waitFor(scenario, "document.getElementById('docScroller').scrollTop > 50")
        }
    }

    /** Forget all reading positions empties the file the places live in. */
    @Test
    fun clearingThePlacesEmptiesTheFile() {
        val places = File(Reader.context.noBackupFilesDir, MainActivity.PLACES_FILE)
        Reader.open("thousand-pages.epub").use { scenario ->
            Reader.waitForBook(scenario)
            Reader.click(scenario, "#nextChapter")
            Reader.waitForBook(scenario)
            Reader.waitUntil("a saved place") { places.isFile && places.length() > 0 }
            Reader.click(scenario, "#settingsButton")
            Reader.click(scenario, "#clearPlaces")
            Reader.waitUntil("the places cleared") { places.isFile && !placesHasAny(places) }
            Reader.waitFor(scenario, "!document.getElementById('statusToast').hidden")
        }
        assertFalse(placesHasAny(places))
    }

    // A line holds the book key, the place "v1;<spine>;<path>;<offset>" and the time.
    private fun placesHas(file: File, spine: Int) =
        file.isFile && file.readLines().any { it.contains("\tv1;$spine;") && !it.contains("\tv1;$spine;;0\t") }

    private fun placesHasAny(file: File) = file.readLines().any { it.contains("v1;") }
}
