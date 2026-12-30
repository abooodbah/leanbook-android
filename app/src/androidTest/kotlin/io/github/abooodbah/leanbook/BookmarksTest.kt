package io.github.abooodbah.leanbook

import androidx.test.core.app.ActivityScenario
import androidx.test.ext.junit.runners.AndroidJUnit4
import java.io.File
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotEquals
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith

/**
 * Bookmarks in the Contents sheet (docs/SPEC.md section 5): the desktop's
 * list and rules, kept in the app's own bookmarks.txt beside places.txt.
 */
@RunWith(AndroidJUnit4::class)
class BookmarksTest {
    private val folder = Reader.context.noBackupFilesDir
    private val file = File(folder, "bookmarks.txt")
    private val damaged = File(folder, "bookmarks-damaged.txt")
    private val places = File(folder, "places.txt")

    /** A folder with a file in it stands where the app writes, so that a save fails. */
    private val inTheWay = File(folder, "bookmarks.txt.new")

    @Before
    @After
    fun startClean() {
        Reader.forgetEverything()
        inTheWay.deleteRecursively()
    }

    @Test
    fun aBookmarkIsAddedInTheContentsSheetAndKeptWithTheBook() {
        Reader.open("thousand-pages.epub").use { scenario ->
            Reader.waitForBook(scenario)
            readOn(scenario)
            // Nothing new in the top bar, and nothing to press while the sheet is closed.
            assertEquals(false, Reader.js(scenario, shown("#addBookmark")))
            openSheet(scenario)
            assertEquals(true, Reader.js(scenario, "document.getElementById('contentsSheet').contains(document.getElementById('addBookmark'))"))
            assertEquals(true, Reader.js(scenario, shown("#addBookmark")))
            Reader.click(scenario, "#addBookmark")
            waitForBookmarks(scenario, 1)
            // The sheet stays, and shows the new bookmark by its chapter and how far into it.
            assertEquals(true, Reader.js(scenario, SHEET_OPEN))
            assertEquals(Reader.text(scenario, "#contentsList a[data-spine='1']"), Reader.text(scenario, "#bookmarksList .bookmark-name"))
            val position = Reader.text(scenario, "#bookmarksList .bookmark-position").orEmpty()
            assertTrue(position, Regex("""\d{1,3}% into the chapter""").matches(position))
            // Another press at the same place adds nothing.
            Reader.click(scenario, "#addBookmark")
            Reader.waitFor(scenario, "document.getElementById('statusToast').textContent.indexOf('already') >= 0")
            waitForBookmarks(scenario, 1)
        }
        // The key, the place, how far and when: no text from the book.
        assertTrue(file.readText(), Regex("""[0-9a-f]{16}\tv1;1;[0-9/]*;\d+\t\d+\t\d+\n""").matches(file.readText()))
        Reader.openPipe("thousand-pages.epub").use { scenario ->
            Reader.waitForBook(scenario)
            openSheet(scenario)
            Reader.click(scenario, "#showBookmarks")
            waitForBookmarks(scenario, 1)
            assertEquals(true, Reader.js(scenario, shown("#bookmarksList .bookmark-go")))
            assertEquals(false, Reader.js(scenario, shown("#contentsList")))
        }
    }

    @Test
    fun aTappedBookmarkClosesTheSheetAndGoesThereAndBackReturns() {
        Reader.open("thousand-pages.epub").use { scenario ->
            Reader.waitForBook(scenario)
            readOn(scenario)
            addBookmark(scenario)
            val place = placesInFile().single()
            Reader.click(scenario, "#showContents")
            Reader.click(scenario, "#contentsList a[data-spine='4']")
            Reader.waitFor(scenario, "!($SHEET_OPEN)")
            Reader.waitForChapterLine(scenario, "LEANBOOK_CHAPTER 4 contents")
            Reader.waitForBook(scenario)

            openSheet(scenario)
            Reader.click(scenario, "#showBookmarks")
            Reader.click(scenario, "#bookmarksList .bookmark-go")
            Reader.waitFor(scenario, "!($SHEET_OPEN)")
            Reader.waitForChapterLine(scenario, "LEANBOOK_CHAPTER 1 bookmark")
            Reader.waitForBook(scenario)
            waitForPlace(scenario, place)
            Reader.waitFor(scenario, "document.getElementById('docScroller').scrollTop > 50")

            Reader.back(scenario)
            Reader.waitForChapterLine(scenario, "LEANBOOK_CHAPTER 4 back")
        }
    }

    @Test
    fun aBookmarkInAPagedRightToLeftOrVerticalBookGoesToItsPage() {
        Reader.prefs().edit().putString("View", "paged").commit()
        for (book in listOf("arabic-rtl.epub", "japanese-vertical.epub", "thousand-pages.epub")) {
            Reader.open(book).use { scenario ->
                Reader.waitForBook(scenario)
                Reader.waitFor(scenario, "Number(document.getElementById('readerPane').dataset.pages) > 1")
                Reader.click(scenario, "#nextPage")
                Reader.waitFor(scenario, "document.getElementById('readerPane').dataset.page === '1'")
                addBookmark(scenario)
                Reader.click(scenario, "#contentsSheet .android-sheet-close")
                Reader.click(scenario, "#previousPage")
                Reader.waitFor(scenario, "document.getElementById('readerPane').dataset.page === '0'")
                openSheet(scenario)
                Reader.click(scenario, "#bookmarksList .bookmark-go")
                Reader.waitFor(scenario, "!($SHEET_OPEN) && document.getElementById('readerPane').dataset.page === '1'")
            }
        }
    }

    @Test
    fun aBookmarkHoldsAfterTheTextGetsLarger() {
        Reader.open("thousand-pages.epub").use { scenario ->
            Reader.waitForBook(scenario)
            readOn(scenario)
            addBookmark(scenario)
            val place = placesInFile().single()
            Reader.click(scenario, "#contentsSheet .android-sheet-close")
            Reader.openSettings(scenario)
            repeat(3) { Reader.click(scenario, "#textLarger") }
            Reader.waitForSetting("TextSize", "135")
            Reader.click(scenario, "#settingsClose")
            Reader.click(scenario, "#previousChapter")
            Reader.waitFor(scenario, "document.getElementById('readerPane').dataset.spine === '0'")
            Reader.waitForBook(scenario)
            openSheet(scenario)
            Reader.click(scenario, "#bookmarksList .bookmark-go")
            Reader.waitForChapterLine(scenario, "LEANBOOK_CHAPTER 1 bookmark")
            Reader.waitForBook(scenario)
            waitForPlace(scenario, place)
        }
    }

    @Test
    fun removingOneLeavesTheSheetOpenAndTheOthersInTheFile() {
        Reader.open("thousand-pages.epub").use { scenario ->
            Reader.waitForBook(scenario)
            addBookmark(scenario)
            Reader.click(scenario, "#contentsSheet .android-sheet-close")
            readOn(scenario)
            addBookmark(scenario, already = 1)
            val (first, second) = placesInFile()
            assertNotEquals(first, second)
            Reader.click(scenario, "#bookmarksList li:first-child .bookmark-remove")
            waitForBookmarks(scenario, 1)
            assertEquals(true, Reader.js(scenario, SHEET_OPEN))
            assertEquals(listOf(second), placesInFile())
        }
    }

    @Test
    fun forgettingThePlacesKeepsTheBookmarksAndRemovingThemAllTakesTwoPresses() {
        Reader.open("thousand-pages.epub").use { scenario ->
            Reader.waitForBook(scenario)
            readOn(scenario)
            addBookmark(scenario)
            Reader.click(scenario, "#contentsSheet .android-sheet-close")
            Reader.waitUntil("a saved place") { places.isFile && places.length() > 0 }
            Reader.openSettings(scenario)
            Reader.click(scenario, "#clearPlaces")
            Reader.waitFor(scenario, "!document.getElementById('statusToast').hidden")
            assertEquals(1, placesInFile().size)

            Reader.click(scenario, "#clearBookmarks")
            Thread.sleep(500)
            assertEquals("one press removes nothing", 1, placesInFile().size)
            Reader.click(scenario, "#clearBookmarks")
            Reader.waitUntil("the bookmarks removed") { file.isFile && file.length() == 0L }
            waitForBookmarks(scenario, 0)
        }
    }

    @Test
    fun aDamagedFileIsKeptBesideTheNewOne() {
        val text = "0123456789abcdef\tv1;1;;0\t0\t5\nnot a bookmark\n"
        file.writeText(text)
        Reader.open("small.epub").use { scenario ->
            Reader.waitForBook(scenario)
            addBookmark(scenario)
        }
        assertEquals(text, damaged.readText())
        assertEquals("the good line is kept", 2, placesInFile().size)
        assertTrue(file.readText().startsWith("0123456789abcdef\tv1;1;;0\t0\t5\n"))
    }

    /** The message is above the sheet, where it can be read. */
    @Test
    fun aBookmarkThatCannotBeSavedIsNotListedAndSaysSo() {
        File(inTheWay, "file").apply { parentFile!!.mkdirs() }.writeText("")
        Reader.open("small.epub").use { scenario ->
            Reader.waitForBook(scenario)
            openSheet(scenario)
            Reader.click(scenario, "#addBookmark")
            Reader.waitFor(scenario, "!document.getElementById('statusToast').hidden")
            waitForBookmarks(scenario, 0)
            assertEquals("", Reader.js(scenario, "(function(){var t=document.getElementById('statusToast'),r=t.getBoundingClientRect();" +
                "var s=document.getElementById('contentsSheet').getBoundingClientRect();" +
                "var hit=document.elementFromPoint((r.left+r.right)/2,(r.top+r.bottom)/2);" +
                "return (hit&&t.contains(hit)?'':'covered by '+(hit&&(hit.id||hit.className)))+(r.bottom<=s.top?'':'over the sheet')})()"))
        }
        assertEquals(false, file.exists())
    }

    @Test
    fun everyControlIsAFullTouchTarget() {
        Reader.open("small.epub").use { scenario ->
            Reader.waitForBook(scenario)
            addBookmark(scenario)
            assertEquals("", Reader.js(scenario, "(function(){var o=[];" +
                "['#showContents','#showBookmarks','#addBookmark','.bookmark-go','.bookmark-remove'].forEach(function(s){" +
                "var n=document.querySelector('#contentsSheet '+s),r=n&&n.getBoundingClientRect();" +
                "if(!r||r.height<43.5||r.width<43.5)o.push(s+' '+(r?r.width+' by '+r.height:'is missing'))});return o.join('; ')})()"))
        }
    }

    /** On to the second section and down it, by hand, as a reader does. */
    private fun readOn(scenario: ActivityScenario<MainActivity>) {
        Reader.click(scenario, "#nextChapter")
        Reader.waitFor(scenario, "document.getElementById('readerPane').dataset.spine === '1'")
        Reader.waitForBook(scenario)
        Reader.swipeUp(scenario)
        Reader.waitFor(scenario, "document.getElementById('docScroller').scrollTop > 100")
        Reader.waitFor(scenario, "/^v1;1;[0-9\\/]+;\\d+$/.test(document.getElementById('readerPane').dataset.place || '')")
    }

    private fun openSheet(scenario: ActivityScenario<MainActivity>) {
        Reader.click(scenario, "#contentsButton")
        Reader.waitFor(scenario, SHEET_OPEN)
    }

    /** Opens the sheet, adds a bookmark and waits until it is listed and saved. */
    private fun addBookmark(scenario: ActivityScenario<MainActivity>, already: Int = 0) {
        openSheet(scenario)
        Reader.click(scenario, "#addBookmark")
        waitForBookmarks(scenario, already + 1)
    }

    private fun waitForBookmarks(scenario: ActivityScenario<MainActivity>, count: Int) =
        Reader.waitFor(scenario, "document.querySelectorAll('#bookmarksList li').length === $count")

    private fun waitForPlace(scenario: ActivityScenario<MainActivity>, place: String) =
        Reader.waitFor(scenario, "document.getElementById('readerPane').dataset.place === '$place'")

    private fun placesInFile(): List<String> = file.readLines().filter { it.isNotEmpty() }.map { it.split('\t')[1] }

    private fun shown(selector: String) =
        "(function(){var n=document.querySelector(\"$selector\");return Boolean(n&&n.getClientRects().length)})()"

    private companion object {
        const val SHEET_OPEN = "!document.getElementById('contentsSheet').hidden"
    }
}
