package io.github.abooodbah.leanbook

import android.os.ParcelFileDescriptor
import androidx.test.ext.junit.runners.AndroidJUnit4
import org.json.JSONObject
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith

/**
 * The desktop's Library and PlaceStore through the app's JNI layer: which
 * book's parts are served, and the places kept for books.
 */
@RunWith(AndroidJUnit4::class)
class LibraryTest {
    @Test
    fun onlyTheActiveBooksCurrentPartsAreServed() {
        BookLibrary().use { library ->
            val small = JSONObject(TestBooks.open(library, TestBooks.file("small.epub")))
            assertEquals("book", small.getString("type"))
            assertEquals(1, small.getInt("tab"))
            assertEquals("/book/1/1/", small.getString("base"))
            val chapter = small.getJSONObject("report").getJSONArray("spine").getJSONObject(1).getString("path")
            assertEquals(200, library.serve("book/1/1/$chapter").status)
            assertEquals("an older generation", 404, library.serve("book/1/2/$chapter").status)

            val chinese = JSONObject(TestBooks.open(library, TestBooks.file("chinese.epub")))
            assertEquals(2, chinese.getInt("tab"))
            assertEquals("the book opened last is the active one", 404, library.serve("book/1/1/$chapter").status)
            assertTrue(library.activate(1))
            assertEquals(200, library.serve("book/1/1/$chapter").status)
            library.close(1)
            assertEquals("a closed book", 404, library.serve("book/1/1/$chapter").status)
            assertFalse("a closed tab cannot be shown again", library.activate(1))
            assertEquals(1, library.count)
        }
    }

    @Test
    fun aClosedLibraryAnswersNothing() {
        val library = BookLibrary()
        val message = JSONObject(TestBooks.open(library, TestBooks.file("small.epub")))
        val chapter = message.getJSONObject("report").getJSONArray("spine").getJSONObject(1).getString("path")
        library.close()
        assertEquals(404, library.serve("book/1/1/$chapter").status)
        assertEquals(0, library.count)
    }

    @Test
    fun aPlaceSavedForABookGoesWithItWhenItOpensAgain() {
        BookLibrary().use { library ->
            val first = JSONObject(TestBooks.open(library, TestBooks.file("small.epub")))
            val key = first.getJSONObject("report").getString("key")
            assertFalse("no place yet", first.has("place"))
            assertTrue(library.setPlace(key, "v1;2;0/3;17", 1_700_000_000))
            assertFalse("a place that breaks the rules is refused", library.setPlace(key, "page 3", 1_700_000_001))
            assertFalse("a key that breaks the rules is refused", library.setPlace("book", "v1;2;0/3;17", 1_700_000_001))
            // A renamed copy is the same book.
            val again = JSONObject(TestBooks.open(library, TestBooks.file("small.epub"), "renamed.epub"))
            assertEquals("v1;2;0/3;17", again.getString("place"))
            assertEquals("$key\tv1;2;0/3;17\t1700000000\n", String(library.placesText(), Charsets.UTF_8))
        }
        BookLibrary().use { library ->
            library.loadPlaces("0123456789abcdef\tv1;0;;0\t5\nnot a line\n".toByteArray())
            assertEquals("0123456789abcdef\tv1;0;;0\t5\n", String(library.placesText(), Charsets.UTF_8))
            library.clearPlaces()
            assertEquals("", String(library.placesText(), Charsets.UTF_8))
        }
    }

    // A pipe cannot seek; the core reads only descriptors that can. The app
    // copies such a stream first (docs/SPEC.md section 4).
    @Test
    fun aDescriptorThatCannotSeekIsRefused() {
        val (read, write) = ParcelFileDescriptor.createPipe()
        write.close()
        BookLibrary().use { library ->
            val message = JSONObject(String(read.use { library.open(it.fd, "piped.epub") }, Charsets.UTF_8))
            assertEquals("bookError", message.getString("type"))
            assertEquals("read-failed", message.getString("code"))
            assertEquals("piped.epub", message.getString("fileName"))
        }
    }

    @Test
    fun theDesktopsErrorsReachThePage() {
        BookLibrary().use { library ->
            for ((name, code) in listOf("drm.epub" to "drm", "zip-bomb.epub" to "compression-ratio")) {
                val message = JSONObject(TestBooks.open(library, TestBooks.file(name)))
                assertEquals(name, "bookError", message.getString("type"))
                assertEquals(name, code, message.getString("code"))
            }
        }
    }
}
