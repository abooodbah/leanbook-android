package io.github.abooodbah.leanbook

import java.io.File
import org.junit.Assert.assertEquals
import org.junit.Test

/**
 * The project began as a copy of another Lean app (docs/ORIGIN.md). No file,
 * string, class or setting may still carry that app's name or its file type,
 * except the files that record where things came from and the scripts that
 * measure LeanBook against that app.
 */
class NamesTest {
    private val root = File("..").canonicalFile

    @Test
    fun noFileCarriesTheOtherAppsName() {
        val found = textFiles().flatMap { file ->
            val relative = file.relativeTo(root).invariantSeparatorsPath
            if (relative in ALLOWED) return@flatMap emptyList()
            val hits = mutableListOf<String>()
            if (FORBIDDEN.containsMatchIn(relative)) hits += "$relative (path)"
            file.readLines().forEachIndexed { index, line ->
                if (FORBIDDEN.containsMatchIn(line)) hits += "$relative:${index + 1}: ${line.trim().take(120)}"
            }
            hits
        }
        assertEquals(emptyList<String>(), found)
    }

    private fun textFiles(): List<File> = root.walkTopDown()
        .onEnter { dir -> dir.name !in SKIPPED_FOLDERS }
        .filter { it.isFile && it.extension.lowercase() !in BINARY }
        .toList()

    private companion object {
        // Built from parts so this file does not name the app itself.
        val FORBIDDEN = Regex("lean" + "doc|\\." + "docx\\b", RegexOption.IGNORE_CASE)

        /** Where the name is the point: the record of origins and the comparison. */
        val ALLOWED = setOf(
            "docs/ORIGIN.md",
            "PROGRESS.md",
            "scripts/update-core.sh",
            // Its one entry puts the name back, to check that this test notices.
            "mutations/names.json",
            "scripts/measure.sh",
            // The measured numbers, beside the other app's.
            "README.md",
            "CHANGELOG.md",
            "docs/releases/v0.1.0.md",
            "docs/releases/v0.1.1.md",
            "docs/releases/v0.2.0.md",
            "scripts/test-measure.sh",
            ".github/workflows/ci.yml",
        )

        val SKIPPED_FOLDERS = setOf(".git", "build", ".gradle", ".cxx", ".idea", ".externalNativeBuild", "node_modules")

        val BINARY = setOf("png", "jpg", "jpeg", "gif", "webp", "woff", "woff2", "ttf", "otf", "jar", "zip", "epub", "apk", "aab", "so", "ico")
    }
}
