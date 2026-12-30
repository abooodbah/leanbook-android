package io.github.abooodbah.leanbook

import java.io.File
import java.security.MessageDigest
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * The files copied from desktop LeanBook are the desktop's, byte for byte.
 * scripts/update-core.sh writes third_party/desktop-files.sha256; a copied
 * file that changes without the sums changing with it fails here, and so
 * does a file added to a copied folder without going through the script.
 */
class DesktopFilesTest {
    private val root = File("..").canonicalFile
    private val sums = File(root, "third_party/desktop-files.sha256").readLines()

    @Test
    fun theSumsNameTheDesktopCommit() {
        assertTrue(sums.first(), Regex("^# Written by scripts/update-core.sh from desktop LeanBook commit [0-9a-f]{40}$").matches(sums.first()))
        val origin = File(root, "docs/ORIGIN.md").readText()
        val commit = sums.first().substringAfterLast(' ')
        assertTrue("docs/ORIGIN.md names $commit", origin.contains(commit))
    }

    @Test
    fun everyCopiedFileIsTheDesktops() {
        val listed = listed()
        assertTrue(listed.isNotEmpty())
        listed.forEach { (path, sum) ->
            val file = File(root, path)
            assertTrue("$path exists", file.isFile)
            assertEquals(path, sum, sha256(file))
        }
    }

    @Test
    fun noFileWasAddedBesideTheCopies() {
        val listed = listed().keys
        val folders = listed.map { it.substringBeforeLast('/') }.toSet()
            .filter { folder -> COPIED_FOLDERS.any { folder == it || folder.startsWith("$it/") } }
        val present = COPIED_FOLDERS.flatMap { folder ->
            File(root, folder).walkTopDown().filter { it.isFile }.map { it.relativeTo(root).invariantSeparatorsPath }.toList()
        }.filter { it.substringAfterLast('/') !in ANDROID_FILES }.toSet()
        assertTrue(folders.toString(), folders.isNotEmpty())
        assertEquals(present.sorted(), present.filter { it in listed }.sorted())
    }

    private fun listed(): Map<String, String> = sums.filter { it.isNotBlank() && !it.startsWith("#") }.associate { line ->
        val (sum, path) = line.split(Regex("\\s+"), limit = 2)
        path to sum
    }

    private fun sha256(file: File): String =
        MessageDigest.getInstance("SHA-256").digest(file.readBytes()).joinToString("") { "%02x".format(it) }

    private companion object {
        /** Folders that hold only copies, apart from the Android files. */
        val COPIED_FOLDERS = listOf(
            "app/src/main/assets/reader",
            "app/src/main/cpp/core",
            "app/src/main/cpp/miniz",
            "app/src/main/cpp/pugixml",
            "native-tests/desktop",
        )
        val ANDROID_FILES = setOf("android-host.js", "android-start.js", "android.css")
    }
}
