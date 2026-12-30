package io.github.abooodbah.leanbook

import java.io.File
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * Version 0.2.0: the version in the build, the changelog entry that is also
 * the release notes, the commands for the tag and the release, and the
 * workflows that build the release files.
 */
class ReleaseTest {
    private val root = File("..").canonicalFile
    private val gradle = File(root, "app/build.gradle.kts").readText()

    @Test
    fun theBuildIsVersion020() {
        assertEquals("0.2.0", Regex("""versionName = "([^"]+)"""").find(gradle)!!.groupValues[1])
        // fastlane's changelogs/3.txt is the text of this version code.
        assertEquals("3", Regex("""versionCode = (\d+)""").find(gradle)!!.groupValues[1])
        assertTrue("no store changelog for version code 3",
            File(root, "fastlane/metadata/android/en-US/changelogs/3.txt").readText().isNotBlank())
    }

    /** The changelog entry and the release notes say the same thing. */
    @Test
    fun theChangelogEntryIsTheReleaseNotes() {
        val changelog = File(root, "CHANGELOG.md").readText()
        val heading = Regex("""(?m)^## \[0\.2\.0] - \d{4}-\d{2}-\d{2}$""").find(changelog)
        assertTrue("CHANGELOG.md has no dated 0.2.0 entry", heading != null)
        val entry = changelog.substring(heading!!.range.last + 1).substringBefore("\n## [").trim()
        val notes = File(root, "docs/releases/v0.2.0.md").readText()
        assertTrue("the release notes need their title", notes.startsWith("# LeanBook for Android 0.2.0"))
        assertTrue("the title is one line", notes.substringBefore("\n").length < 120)
        assertEquals(entry, notes.substringAfter("\n").trim())
    }

    @Test
    fun theReleaseTextFollowsTheWritingRules() {
        val problems = mutableListOf<String>()
        for (name in listOf("CHANGELOG.md", "docs/releases/v0.2.0.md")) {
            val text = File(root, name).readText()
            val lower = text.lowercase()
            if ('\u2014' in text) problems += "$name has an em dash"
            // Built from parts so this file does not contain what it bans.
            listOf("co-authored" + "-by", "claude" + "-session", "generated" + " with", "generated" + " by",
                "claude" + ".ai", "claude" + ".com", "anthro" + "pic", "seam" + "less", "power" + "ful")
                .filter { it in lower }.forEach { problems += "$name says \"$it\"" }
            if ("emulator" !in lower) problems += "$name must say its numbers come from an emulator"
        }
        assertEquals("", problems.joinToString("; "))
    }

    /** This session cannot push tags; the owner runs these. */
    @Test
    fun progressGivesTheTagAndReleaseCommands() {
        val progress = File(root, "PROGRESS.md").readText()
        for (command in listOf("git tag -a v0.2.0", "git push origin v0.2.0", "gh release create v0.2.0",
            "--notes-file docs/releases/v0.2.0.md", "gh workflow run release.yml")) {
            assertTrue("PROGRESS.md lacks: $command", command in progress)
        }
    }

    @Test
    fun theReleaseFilesAreBuiltInCi() {
        val release = File(root, ".github/workflows/release.yml").readText()
        assertTrue("release.yml names the APK", "LeanBook-\$version.apk" in release)
        assertTrue("release.yml checks the signer", "apksigner" in release)
        assertTrue("release.yml attaches sums", "sha256sum" in release)
        val bundle = File(root, ".github/workflows/play-bundle.yml").readText()
        assertTrue("play-bundle.yml names the bundle", "LeanBook-\$version-play.aab" in bundle)
    }
}
