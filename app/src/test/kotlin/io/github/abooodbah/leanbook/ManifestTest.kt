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
}
