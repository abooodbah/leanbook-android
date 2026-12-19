package io.github.abooodbah.leanbook

import java.io.File
import javax.xml.parsers.DocumentBuilderFactory
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test
import org.w3c.dom.Element

/**
 * Reads the source manifest. The merged manifest of the release APK is checked
 * again in CI with aapt2, because a library could add permissions there.
 */
class ManifestTest {
    private val android = "http://schemas.android.com/apk/res/android"

    private val manifest: Element by lazy {
        val factory = DocumentBuilderFactory.newInstance().apply { isNamespaceAware = true }
        factory.newDocumentBuilder().parse(File("src/main/AndroidManifest.xml")).documentElement
    }

    private fun elements(name: String): List<Element> {
        val nodes = manifest.getElementsByTagName(name)
        return (0 until nodes.length).map { nodes.item(it) as Element }
    }

    private fun Element.attr(name: String): String = getAttributeNS(android, name)

    @Test
    fun requestsNoPermissions() {
        val requested = elements("uses-permission") + elements("uses-permission-sdk-23")
        assertEquals(emptyList<String>(), requested.map { it.attr("name") })
    }

    @Test
    fun webViewSendsNothing() {
        val meta = elements("meta-data").associate { it.attr("name") to it.attr("value") }
        assertEquals("true", meta["android.webkit.WebView.MetricsOptOut"])
        assertEquals("false", meta["android.webkit.WebView.EnableSafeBrowsing"])
    }

    @Test
    fun keepsNoBackupOfTheReadersData() {
        val application = elements("application").single()
        assertEquals("false", application.attr("allowBackup"))
    }

    @Test
    fun oneActivityStartsFromTheLauncher() {
        val activities = elements("activity")
        assertEquals(listOf(".MainActivity"), activities.map { it.attr("name") })
        val filters = activities.single().getElementsByTagName("action")
        val actions = (0 until filters.length).map { (filters.item(it) as Element).attr("name") }
        assertTrue(actions.toString(), "android.intent.action.MAIN" in actions)
    }

    @Test
    fun theAppIsLeanBook() {
        val build = File("build.gradle.kts").readText()
        assertTrue(build.contains("namespace = \"io.github.abooodbah.leanbook\""))
        assertTrue(build.contains("applicationId = \"io.github.abooodbah.leanbook\""))
    }

    private fun filters(): List<Element> {
        val nodes = elements("activity").single().getElementsByTagName("intent-filter")
        return (0 until nodes.length).map { nodes.item(it) as Element }
    }

    private fun Element.children(name: String): List<Element> {
        val nodes = getElementsByTagName(name)
        return (0 until nodes.length).map { nodes.item(it) as Element }
    }

    /** Open with and Share, by docs/SPEC.md section 5. */
    @Test
    fun opensEpubBooksFromOtherApps() {
        val byAction = filters().groupBy { filter -> filter.children("action").single().attr("name") }
        val views = byAction.getValue("android.intent.action.VIEW")
        val types = views.map { filter -> filter.children("data").map { it.attr("mimeType") }.filter { it.isNotEmpty() }.toSet() }
        assertEquals(listOf(setOf("application/epub+zip"), setOf("application/octet-stream", "application/zip")), types)
        views.forEach { filter ->
            assertEquals(setOf("content"), filter.children("data").map { it.attr("scheme") }.filter { it.isNotEmpty() }.toSet())
            val categories = filter.children("category").map { it.attr("name") }.toSet()
            assertTrue(categories.toString(), "android.intent.category.DEFAULT" in categories)
        }
        // Generic data only by name: every pattern ends in .epub.
        val patterns = views[1].children("data").map { it.attr("pathPattern") }.filter { it.isNotEmpty() }
        assertTrue(patterns.toString(), patterns.isNotEmpty() && patterns.all { it.lowercase().endsWith("\\.epub") })
        val sends = byAction.getValue("android.intent.action.SEND")
        assertEquals(setOf("application/epub+zip"), sends.single().children("data").map { it.attr("mimeType") }.toSet())
    }
}
