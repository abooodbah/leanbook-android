package io.github.abooodbah.leanbook

import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import java.io.File
import java.util.Random
import org.json.JSONObject
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith

/**
 * Damaged books through the core built for Android: every generated book cut
 * short at many lengths, with bytes overwritten at random, and with spans
 * zeroed, the same each run (fixed seeds). Each one must open or be refused
 * with the reader's message, serve every chapter it names or refuse it, and
 * survive Find, without the app's process dying. The desktop's libFuzzer
 * harness runs on the runner in CI as well (the "Fuzz the core" job).
 */
@RunWith(AndroidJUnit4::class)
class DamagedBooksTest {
    private val folder = File(InstrumentationRegistry.getInstrumentation().targetContext.cacheDir, "damaged").apply { mkdirs() }

    @Test
    fun damagedBooksOpenOrAreRefusedWithoutACrash() {
        var opened = 0
        var refused = 0
        val codes = HashSet<String>()
        for (name in TestBooks.names) {
            // The 30 MB picture book is damaged in a few ways only, to keep
            // the run short; its pictures are not where its structure is.
            val original = TestBooks.bytes(name)
            for ((index, damaged) in variants(original, name.hashCode().toLong(), if (original.size > 4_000_000) 6 else 60).withIndex()) {
                val file = File(folder, "$index-$name")
                file.writeBytes(damaged)
                BookLibrary().use { library ->
                    val message = JSONObject(TestBooks.open(library, file))
                    when (message.getString("type")) {
                        "book" -> {
                            opened += 1
                            exercise(library, message)
                        }
                        "bookError" -> {
                            refused += 1
                            codes += message.getString("code")
                            assertTrue(message.getString("message").isNotEmpty())
                        }
                        else -> throw AssertionError("unexpected message for $index-$name: $message")
                    }
                }
                file.delete()
            }
        }
        assertTrue("some damaged books still open: $opened", opened > 20)
        assertTrue("some are refused: $refused", refused > 200)
        assertTrue("the refusals name the core's codes: $codes", "corrupt-zip" in codes || "not-a-book" in codes)
    }

    private fun exercise(library: BookLibrary, message: JSONObject) {
        val tab = message.getInt("tab")
        val base = message.getString("base").removePrefix("/")
        val spine = message.getJSONObject("report").getJSONArray("spine")
        for (index in 0 until spine.length()) {
            val part = library.serve(base + spine.getJSONObject(index).getString("path").split('/').joinToString("/") { android.net.Uri.encode(it) })
            assertTrue("status ${part.status}", part.status == 200 || part.status == 404)
            if (part.status == 404) assertEquals(0, part.body.size)
        }
        val found = JSONObject(String(library.find(tab, "the", 1), Charsets.UTF_8))
        assertEquals("findResults", found.getString("type"))
    }

    /** [count] damaged copies of [book]: cuts, overwritten bytes and zeroed spans. */
    private fun variants(book: ByteArray, seed: Long, count: Int): Sequence<ByteArray> = sequence {
        val random = Random(seed)
        repeat(count) { round ->
            yield(
                when (round % 3) {
                    0 -> book.copyOf(random.nextInt(book.size))
                    1 -> book.copyOf().also { copy ->
                        repeat(1 + random.nextInt(16)) { copy[random.nextInt(copy.size)] = random.nextInt(256).toByte() }
                    }
                    else -> book.copyOf().also { copy ->
                        val start = random.nextInt(copy.size)
                        val end = minOf(copy.size, start + 1 + random.nextInt(4096))
                        java.util.Arrays.fill(copy, start, end, 0)
                    }
                },
            )
        }
    }
}
