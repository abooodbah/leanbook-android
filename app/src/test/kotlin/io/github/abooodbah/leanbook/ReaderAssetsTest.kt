package io.github.abooodbah.leanbook

import java.io.File
import java.security.MessageDigest
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

/** The reader page as the APK carries it (docs/SPEC.md section 2). */
class ReaderAssetsTest {
    private val root = File("..").canonicalFile
    private val reader = File(root, "app/src/main/assets/reader")
    private val page = File(reader, "reader.html").readText()

    private val androidLines = listOf(
        """    <link rel="stylesheet" href="/android.css" />""",
        """    <script src="/android-host.js" defer></script>""",
        """    <script src="/android-start.js" defer></script>""",
    )

    /** reader.html is the desktop's with three lines added and nothing else changed. */
    @Test
    fun thePageIsTheDesktopsWithThreeAndroidLines() {
        val lines = page.split("\n")
        androidLines.forEach { assertEquals(it, 1, lines.count { line -> line == it }) }
        val desktop = lines.filter { it !in androidLines }.joinToString("\n")
        val sums = File(root, "third_party/desktop-files.sha256").readLines()
        val recorded = sums.single { it.startsWith("# The desktop's reader.html") }.substringAfterLast(' ')
        assertEquals(recorded, sha256(desktop.toByteArray()))
    }

    /** The bridge must exist when reader.js starts, and the start script needs the reader listening. */
    @Test
    fun theBridgeLoadsBeforeTheReader() {
        val scripts = Regex("""<script src="/([^"]+)" defer></script>""").findAll(page).map { it.groupValues[1] }.toList()
        assertEquals(listOf("android-host.js", "text.js", "find.js", "reader.js", "android-start.js"), scripts)
        val styles = Regex("""<link rel="stylesheet" href="/([^"]+)" />""").findAll(page).map { it.groupValues[1] }.toList()
        assertEquals(listOf("reader.css", "android.css"), styles)
    }

    /** Every file the page and its styles name is in the APK, with a type the desktop's rules serve. */
    @Test
    fun everyFileThePageNamesIsThere() {
        val named = Regex("""(?:src|href)="/([^"]+)"""").findAll(page).map { it.groupValues[1] } +
            Regex("""url\("?/([^")]+)"?\)""").findAll(File(reader, "reader.css").readText()).map { it.groupValues[1] }
        val types = listOf(".html", ".css", ".js", ".woff2", ".svg", ".png")
        named.toSet().forEach { path ->
            assertTrue("$path is in the APK", File(reader, path).isFile)
            assertTrue("$path has a served type", types.any { path.endsWith(it) })
        }
    }

    /** The licences of the fonts and libraries ship in the APK, as in the repository. */
    @Test
    fun theNoticesShipWithTheApp() {
        val notices = File(root, "THIRD_PARTY_NOTICES.md").readText()
        assertEquals(notices, File(root, "app/src/main/assets/THIRD_PARTY_NOTICES.md").readText())
        listOf("miniz", "pugixml", "IBM Plex", "SIL Open Font License").forEach {
            assertTrue("$it in the notices", notices.contains(it))
        }
    }

    private fun sha256(bytes: ByteArray): String =
        MessageDigest.getInstance("SHA-256").digest(bytes).joinToString("") { "%02x".format(it) }
}
