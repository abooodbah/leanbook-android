package io.github.abooodbah.leanbook

import androidx.test.ext.junit.runners.AndroidJUnit4
import java.security.MessageDigest
import org.json.JSONObject
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith

/**
 * The proof that a phone reads books the way the desktop does: the core
 * built for Android, called through the app's JNI layer, gives the same
 * bytes as the desktop core for every book the desktop's make_books.py
 * writes. Compared are the reader's message for the book (its package and
 * contents), each served chapter, the cover, and the Find results for every
 * query of find-cases.txt and book-dump-queries.txt.
 *
 * desktop-core-output.txt is written by scripts/desktop-core-output.sh from
 * the desktop repository itself (native-tests/BookDump.cpp); CI also checks
 * that this app's copy of the core, built for the runner, writes it again.
 */
@RunWith(AndroidJUnit4::class)
class CoreOutputTest {
    @Test
    fun theCoreBuiltForAndroidWritesWhatTheDesktopCoreWrites() {
        val expected = String(TestBooks.coreFile("desktop-core-output.txt"), Charsets.UTF_8).lines().filter { it.isNotEmpty() }
        val actual = dump()
        assertEquals(
            "the same books",
            expected.filter { it.startsWith("book ") },
            actual.filter { it.startsWith("book ") },
        )
        assertTrue("at least 16 books", actual.count { it.startsWith("book ") } >= 16)
        expected.zip(actual).forEachIndexed { index, (want, got) ->
            assertEquals("line ${index + 1}", want, got)
        }
        assertEquals("line count", expected.size, actual.size)
    }

    /** The lines native-tests/BookDump.cpp writes, from the app's core. */
    private fun dump(): List<String> {
        val queries = cases() + String(TestBooks.coreFile("book-dump-queries.txt"), Charsets.UTF_8)
            .lines().filter { it.isNotEmpty() && !it.startsWith("#") }
        val lines = ArrayList<String>()
        for (name in TestBooks.names) {
            lines += "book $name"
            BookLibrary().use { library ->
                val message = TestBooks.open(library, TestBooks.file(name))
                lines += "open ${measure(message.toByteArray(Charsets.UTF_8))}"
                if (!message.startsWith("{\"type\":\"book\",\"tab\":1,")) return@use
                val report = JSONObject(message).getJSONObject("report")
                val spine = report.getJSONArray("spine")
                for (index in 0 until spine.length()) {
                    val part = library.serve("book/1/1/" + encodePath(spine.getJSONObject(index).getString("path")))
                    lines += "serve $index ${part.status} ${String(part.contentType, Charsets.UTF_8)} ${measure(part.body)}"
                }
                val cover = report.getString("cover")
                if (cover.isNotEmpty()) {
                    val part = library.serve("book/1/1/" + encodePath(cover))
                    lines += "cover ${part.status} ${String(part.contentType, Charsets.UTF_8)} ${measure(part.body)}"
                }
                queries.forEachIndexed { index, query ->
                    lines += "find $index ${measure(library.find(1, query.toByteArray(Charsets.UTF_8), index))}"
                }
            }
        }
        return lines
    }

    /** The query column of find-cases.txt, with its escapes. */
    private fun cases(): List<String> = String(TestBooks.coreFile("find-cases.txt"), Charsets.UTF_8)
        .split('\n').map { it.removeSuffix("\r") }
        .filter { it.isNotEmpty() && !it.startsWith("#") }
        .map { unescape(it.substringBefore('\t')) }

    private fun unescape(text: String): String {
        val out = StringBuilder()
        var index = 0
        while (index < text.length) {
            val c = text[index]
            if (c == '\\' && index + 1 < text.length) {
                when (text[index + 1]) {
                    't' -> { out.append('\t'); index += 2; continue }
                    '\\' -> { out.append('\\'); index += 2; continue }
                    'u' -> if (index + 5 < text.length) {
                        out.append(text.substring(index + 2, index + 6).toInt(16).toChar()); index += 6; continue
                    }
                }
            }
            out.append(c)
            index += 1
        }
        return out.toString()
    }

    private fun measure(bytes: ByteArray): String =
        "${bytes.size} " + MessageDigest.getInstance("SHA-256").digest(bytes).joinToString("") { "%02x".format(it) }

    private fun encodePath(path: String): String {
        val out = StringBuilder()
        for (byte in path.toByteArray(Charsets.UTF_8)) {
            val c = byte.toInt() and 0xff
            val ch = c.toChar()
            if (ch in 'A'..'Z' || ch in 'a'..'z' || ch in '0'..'9' || ch in "-._~/") out.append(ch) else out.append("%%%02X".format(c))
        }
        return out.toString()
    }
}
