package io.github.abooodbah.leanbook

import android.content.Intent
import android.content.pm.PackageManager
import android.net.Uri
import android.os.StrictMode
import androidx.test.core.app.ActivityScenario
import androidx.test.ext.junit.runners.AndroidJUnit4
import java.io.File
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith

/** How books reach the reader: Open with, a share, files and pipes, and books that cannot open. */
@RunWith(AndroidJUnit4::class)
class OpenBookTest {
    @Before
    fun startClean() = Reader.forgetEverything()

    private fun assertShowsSmallBook(scenario: ActivityScenario<MainActivity>) {
        Reader.waitForBook(scenario)
        assertEquals("The Lantern Keeper", Reader.text(scenario, "#fileName"))
        val opened = Reader.chapterLines(scenario)
        assertTrue(opened.toString(), opened.any { it.startsWith("LEANBOOK_CHAPTER ") && it.endsWith(" open") })
    }

    @Test
    fun aBookFromAFileOpens() {
        Reader.open("small.epub").use { scenario -> assertShowsSmallBook(scenario) }
    }

    /** A pipe cannot seek: the book is copied to the cache, read, and the copy is gone at once. */
    @Test
    fun aBookFromAPipeOpensAndLeavesNoCopy() {
        Reader.openPipe("small.epub").use { scenario ->
            assertShowsSmallBook(scenario)
            val copies = File(Reader.context.cacheDir, MainActivity.COPY_FOLDER).listFiles().orEmpty()
            assertEquals(emptyList<File>(), copies.toList())
            // The core still reads the deleted copy through its descriptor.
            Reader.click(scenario, "#nextChapter")
            Reader.waitUntil("the next chapter") { Reader.chapterLines(scenario).any { it.endsWith(" next") } }
            Reader.waitForBook(scenario)
            assertTrue(Reader.chapterText(scenario).isNotBlank())
        }
    }

    @Test
    fun aSharedBookOpens() {
        val share = Intent(Intent.ACTION_SEND)
            .setType(Reader.EPUB)
            .putExtra(Intent.EXTRA_STREAM, BookProvider.pipe("small.epub"))
            .setClass(Reader.context, MainActivity::class.java)
            .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
        ActivityScenario.launch<MainActivity>(share).use { scenario -> assertShowsSmallBook(scenario) }
    }

    /** Open with: EPUB by type, and generic data or ZIP only when the name ends in .epub. */
    @Test
    fun otherAppsCanOpenBooksWithLeanBook() {
        fun opens(uri: String, type: String, action: String = Intent.ACTION_VIEW): Boolean {
            val intent = Intent(action).setPackage(Reader.context.packageName)
            if (action == Intent.ACTION_SEND) {
                intent.setType(type).putExtra(Intent.EXTRA_STREAM, Uri.parse(uri))
            } else {
                intent.setDataAndType(Uri.parse(uri), type)
            }
            return Reader.context.packageManager.queryIntentActivities(intent, PackageManager.MATCH_DEFAULT_ONLY)
                .any { it.activityInfo.name == MainActivity::class.java.name }
        }
        assertTrue(opens("content://files.example/book/7", Reader.EPUB))
        assertTrue(opens("content://files.example/books/The.Lantern.Keeper.epub", "application/octet-stream"))
        assertTrue(opens("content://files.example/books/lantern.epub", "application/zip"))
        assertTrue(opens("content://files.example/b/7", Reader.EPUB, Intent.ACTION_SEND))
        assertEquals(false, opens("content://files.example/books/notes.txt", "application/octet-stream"))
        assertEquals(false, opens("content://files.example/books/report.zip", "application/zip"))
        assertEquals(false, opens("content://files.example/books/page.html", "text/html"))
    }

    private fun assertError(scenario: ActivityScenario<MainActivity>, code: String) {
        Reader.waitForError(scenario)
        val expected = Reader.js(scenario, "LeanBookText.text(document.documentElement.lang, 'error.$code')")
        assertEquals(expected, Reader.text(scenario, "#stateMessage"))
    }

    @Test
    fun aBookWithDrmIsRefusedWithTheDesktopsWords() {
        Reader.open("drm.epub").use { scenario -> assertError(scenario, "drm") }
    }

    /**
     * A file path is read with the app's own access, not the sender's, so
     * the app refuses it, even for a book in its own folder.
     */
    @Test
    fun aFilePathIsNotOpened() {
        val book = File(Reader.context.filesDir, "small.epub")
        book.writeBytes(TestBooks.bytes("small.epub"))
        // Android stops an app from sending a file path, as another app
        // might still do; the test lifts that check while it sends one.
        val policy = StrictMode.getVmPolicy()
        StrictMode.setVmPolicy(StrictMode.VmPolicy.Builder().build())
        try {
            ActivityScenario.launch<MainActivity>(Reader.viewIntent(Uri.fromFile(book))).use { scenario ->
                assertError(scenario, "read-failed")
            }
        } finally {
            StrictMode.setVmPolicy(policy)
            book.delete()
        }
    }

    @Test
    fun aBookThatCannotBeReadSaysSo() {
        val missing = Uri.parse("content://${BookProvider.AUTHORITY}/nowhere/small.epub")
        ActivityScenario.launch<MainActivity>(Reader.viewIntent(missing)).use { scenario ->
            assertError(scenario, "read-failed")
        }
    }

    /** One book at a time: the next book replaces the one shown, in the page and in the core. */
    @Test
    fun anotherBookReplacesTheOneShown() {
        Reader.open("small.epub").use { scenario ->
            Reader.waitForBook(scenario)
            Reader.newIntent(scenario, Reader.viewIntent(BookProvider.file("chinese.epub")))
            Reader.waitFor(scenario, "document.getElementById('fileName').textContent !== 'The Lantern Keeper'")
            Reader.waitForBook(scenario)
            Reader.waitUntil("one book in the core") { Reader.onActivity(scenario) { it.libraryForTest.count } == 1 }
            // The page holds one tab, the new book's; the strip itself is hidden.
            assertEquals(1L, (Reader.js(scenario, "document.querySelectorAll('#tabStrip .tab').length") as Number).toLong())
        }
    }

    /** The same book again, even from another place, stays where it is. */
    @Test
    fun theSameBookAgainStaysOpen() {
        Reader.open("small.epub").use { scenario ->
            Reader.waitForBook(scenario)
            Reader.click(scenario, "#nextChapter")
            Reader.waitForBook(scenario)
            val spine = Reader.spine(scenario)
            Reader.newIntent(scenario, Reader.viewIntent(BookProvider.pipe("small.epub")))
            // Nothing on the page changes, so give the copy time to open and close.
            android.os.SystemClock.sleep(3000)
            assertEquals(1, Reader.onActivity(scenario) { it.libraryForTest.count })
            assertEquals(spine, Reader.spine(scenario))
            assertEquals("The Lantern Keeper", Reader.text(scenario, "#fileName"))
        }
    }
}
