package io.github.abooodbah.leanbook

import java.io.File
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * The store listing, the fastlane metadata and the README: Play's length
 * limits, the same words in store/ and fastlane/, the writing rules, and no
 * number in the README that PROGRESS.md does not record as measured.
 */
class StoreTextTest {
    private val root = File("..").canonicalFile
    private val store = File(root, "store")
    private val fastlane = File(root, "fastlane/metadata/android/en-US")

    @Test
    fun theListingFitsPlaysLimits() {
        val title = File(fastlane, "title.txt").readText().trim()
        assertEquals("LeanBook", title)
        val short = File(store, "short-description.txt").readText().trim()
        assertTrue("short description: ${short.length} characters", short.length in 10..80)
        val full = File(store, "full-description.txt").readText().trim()
        assertTrue("full description: ${full.length} characters", full.length in 200..4000)
    }

    @Test
    fun fastlaneHoldsTheSameWordsAsTheStoreFolder() {
        assertEquals(File(store, "short-description.txt").readText(), File(fastlane, "short_description.txt").readText())
        assertEquals(File(store, "full-description.txt").readText(), File(fastlane, "full_description.txt").readText())
    }

    @Test
    fun everyVersionCodeHasAChangelog() {
        val gradle = File(root, "app/build.gradle.kts").readText()
        val code = Regex("""versionCode = (\d+)""").find(gradle)!!.groupValues[1]
        val changelog = File(fastlane, "changelogs/$code.txt")
        assertTrue("missing $changelog", changelog.isFile)
        assertTrue("changelog over 500 characters", changelog.readText().trim().length in 1..500)
    }

    @Test
    fun theStoreFolderHasWhatPlayConsoleAsksFor() {
        for (name in listOf("closed-test.md", "data-safety.md", "content-rating.md", "icon-512.png", "feature-graphic.png")) {
            assertTrue("missing store/$name", File(store, name).isFile)
        }
        val shots = File(store, "screenshots").listFiles().orEmpty().map { it.name }.sorted()
        assertEquals(listOf("arabic.png", "dark.png", "japanese.png", "light.png"), shots)
        val phone = File(fastlane, "images/phoneScreenshots").listFiles().orEmpty().map { it.name }.sorted()
        assertEquals(listOf("1.png", "2.png", "3.png", "4.png"), phone)
    }

    @Test
    fun theWritingRulesHold() {
        val files = listOf(File(root, "README.md")) +
            store.walk().filter { it.isFile && it.extension in setOf("md", "txt") } +
            fastlane.walk().filter { it.isFile && it.extension == "txt" }
        // Built from parts so this file does not contain what it bans.
        val banned = listOf(
            "seam" + "less", "power" + "ful", "blazing" + " fast", "revolution" + "ary", "effort" + "less",
            "cutting" + "-edge", "world" + "-class", "best" + "-in-class", "ultra" + "-lightweight", "lorem ipsum",
        )
        val attribution = listOf(
            "co-authored" + "-by", "claude" + "-session", "generated" + " with", "generated" + " by",
            "claude" + ".ai", "claude" + ".com", "anthro" + "pic",
        )
        val problems = mutableListOf<String>()
        for (file in files) {
            assertTrue("missing $file", file.isFile)
            val text = file.readText()
            val lower = text.lowercase()
            val name = file.relativeTo(root).path
            if ('\u2014' in text) problems += "$name has an em dash"
            banned.filter { it in lower }.forEach { problems += "$name says \"$it\"" }
            attribution.filter { it in lower }.forEach { problems += "$name carries attribution ($it)" }
            if (Regex("""\bsecure\b""", RegexOption.IGNORE_CASE).containsMatchIn(text)) problems += "$name says \"secure\""
        }
        assertEquals("", problems.joinToString("; "))
    }

    /** The README points to the 0.1.0 release and says how to check a download. */
    @Test
    fun theReadmeOffersTheRelease() {
        val readme = File(root, "README.md").readText()
        assertTrue("no link to the release", "https://github.com/abooodbah/leanbook-android/releases/tag/v0.1.0" in readme)
        assertTrue("no word on the sums", ".sha256" in readme)
        assertTrue("no word on the attestation", "gh attestation verify" in readme)
    }

    /**
     * Every number in the README's measurement section appears in
     * PROGRESS.md's "Measured numbers", where each comes with its CI run.
     */
    @Test
    fun theReadmeShowsOnlyMeasuredNumbers() {
        val readme = File(root, "README.md").readText()
        val section = readme.substringAfter("## Measured", "").substringBefore("\n## ")
        assertTrue("the README has no measurement section", section.isNotBlank())
        val progress = File(root, "PROGRESS.md").readText().substringAfter("## Measured numbers").substringBefore("\n## ")
        val measured = numbers(progress)
        val unmeasured = numbers(section).filter { it !in measured }
        assertEquals("numbers in the README that PROGRESS.md does not record", emptyList<String>(), unmeasured)
        assertTrue("the README must say the numbers come from an emulator", "emulator" in section)
    }

    // Numbers of two or more digits, with their thousands commas; API levels
    // and the like are named in words beside them in both files.
    private fun numbers(text: String) =
        Regex("""\b\d{1,3}(?:,\d{3})+\b|\b\d{2,}\b""").findAll(text.replace(Regex("""https?://\S+"""), ""))
            .map { it.value }.toSet()
}
