package io.github.abooodbah.leanbook

import android.app.Activity
import android.app.Instrumentation
import android.content.Intent
import android.net.Uri
import android.webkit.WebResourceRequest
import android.webkit.WebResourceResponse
import androidx.test.core.app.ActivityScenario
import androidx.test.ext.junit.runners.AndroidJUnit4
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith

/**
 * The desktop's safety rules on the phone (docs/SPEC.md sections 3 and 4): the
 * requests the app answers, the headers it sends, and a book that tries every
 * way out.
 */
@RunWith(AndroidJUnit4::class)
class SafetyTest {
    private val origin = HostRules.ORIGIN

    @Before
    fun startClean() = Reader.forgetEverything()

    private class Get(private val url: String, private val method: String = "GET") : WebResourceRequest {
        override fun getUrl(): Uri = Uri.parse(url)
        override fun isForMainFrame() = false
        override fun isRedirect() = false
        override fun hasGesture() = false
        override fun getMethod() = method
        override fun getRequestHeaders(): Map<String, String> = emptyMap()
    }

    /** What the app's WebView client answers for [url]. */
    private fun answer(scenario: ActivityScenario<MainActivity>, url: String, method: String = "GET"): WebResourceResponse =
        Reader.onActivity(scenario) { activity ->
            val view = activity.webViewForTest!!
            view.webViewClient.shouldInterceptRequest(view, Get(url, method))!!
        }

    private fun header(response: WebResourceResponse, name: String): String? =
        response.responseHeaders.entries.firstOrNull { it.key.equals(name, ignoreCase = true) }?.value

    @Test
    fun onlyTheAppOriginIsAnswered() {
        ActivityScenario.launch(MainActivity::class.java).use { scenario ->
            Reader.waitForEmpty(scenario)
            for (url in listOf(
                "http://127.0.0.1:9/pixel.png",
                "https://example.com/",
                "https://app.leanbook.invalid.example.com/reader.html",
                "http://app.leanbook.invalid/reader.html",
                "file:///system/etc/hosts",
                "content://${BookProvider.AUTHORITY}/file/small.epub",
            )) {
                val response = answer(scenario, url)
                assertEquals(url, 403, response.statusCode)
                assertEquals(url, 0, response.data.available())
                assertTrue(url, url in Reader.onActivity(scenario) { it.blockedRequests.toList() })
            }
            for (path in listOf("../reader.html", "reader.txt", "THIRD_PARTY_NOTICES.md", "fonts/", "a//b.js", ".hidden.js")) {
                assertEquals(path, 404, answer(scenario, origin + path).statusCode)
            }
            assertEquals("not GET", 404, answer(scenario, origin + "reader.html", "POST").statusCode)
        }
    }

    @Test
    fun everyAnswerForbidsSniffingAndCaching() {
        ActivityScenario.launch(MainActivity::class.java).use { scenario ->
            Reader.waitForEmpty(scenario)
            val page = answer(scenario, origin + "reader.html?lang=en")
            assertEquals(200, page.statusCode)
            assertEquals("text/html", page.mimeType)
            assertEquals("utf-8", page.encoding)
            for (response in listOf(page, answer(scenario, origin + "nothing.js"), answer(scenario, "https://example.com/"))) {
                assertEquals("nosniff", header(response, "X-Content-Type-Options"))
                assertEquals("no-store", header(response, "Cache-Control"))
            }
            assertEquals("font/woff2", answer(scenario, origin + "fonts/ibm-plex-sans-latin-400-normal.woff2").mimeType)
        }
    }

    /** Book parts are served only for the book shown, with the desktop's policy. */
    @Test
    fun bookPartsCarryTheBookPolicy() {
        Reader.open("small.epub").use { scenario ->
            Reader.waitForBook(scenario)
            val chapter = Reader.js(scenario, "document.getElementById('chapterFrame').contentDocument.URL") as String
            assertTrue(chapter, chapter.startsWith(origin + "book/"))
            val part = answer(scenario, chapter)
            assertEquals(200, part.statusCode)
            assertEquals(HostRules.BOOK_PART_POLICY, header(part, "Content-Security-Policy"))
            assertEquals("nosniff", header(part, "X-Content-Type-Options"))
            // Another generation or tab of the same path: nothing, still with the policy.
            val tab = chapter.removePrefix(origin + "book/").substringBefore('/')
            val other = chapter.replaceFirst("book/$tab/1/", "book/$tab/2/")
            val refused = answer(scenario, other)
            assertEquals(404, refused.statusCode)
            assertEquals(HostRules.BOOK_PART_POLICY, header(refused, "Content-Security-Policy"))
            assertEquals(404, answer(scenario, chapter.replaceFirst("book/$tab/", "book/999/")).statusCode)
            assertEquals(404, answer(scenario, chapter, "POST").statusCode)
        }
    }

    @Test
    fun navigationFollowsTheDesktopsRule() {
        assertTrue(HostRules.allowedNavigation(origin + "reader.html?lang=ja"))
        assertTrue(HostRules.allowedNavigation("about:blank"))
        assertTrue(HostRules.allowedNavigation(origin + "book/1/1/Text/a.xhtml"))
        assertFalse(HostRules.allowedNavigation(origin + "reader.html?lang=fr"))
        assertFalse(HostRules.allowedNavigation("https://example.com/"))
        assertFalse(HostRules.allowedNavigation("javascript:alert(1)"))
    }

    @Test
    fun onlyWebAndMailLinksLeaveTheApp() {
        assertEquals("https://example.com/a", HostRules.externalLink("HTTPS://example.com/a"))
        assertEquals("mailto:a@example.com?subject=Hi", HostRules.externalLink("mailto:a@example.com?subject=Hi&attach=/etc/hosts"))
        assertNull(HostRules.externalLink("javascript:alert(1)"))
        assertNull(HostRules.externalLink("file:///sdcard/a.epub"))
        assertNull(HostRules.externalLink("intent://scan#Intent;scheme=zxing;end"))
        assertNull(HostRules.externalLink("https:///no-host"))
    }

    /**
     * desktop make_books.py's hostile book tries scripts, handlers, forms,
     * frames, remote files and a cover over the reader. Nothing runs, nothing
     * leaves, and the next chapter reads.
     */
    @Test
    fun aHostileBookStaysInert() {
        var chooser: Intent? = null
        val monitor = object : Instrumentation.ActivityMonitor() {
            override fun onStartActivity(intent: Intent): Instrumentation.ActivityResult? {
                if (intent.action != Intent.ACTION_CHOOSER) return null
                chooser = intent
                return Instrumentation.ActivityResult(Activity.RESULT_CANCELED, null)
            }
        }
        Reader.instrumentation.addMonitor(monitor)
        try {
            Reader.open("hostile.epub").use { scenario ->
                Reader.waitForBook(scenario)
                val frameTitle = "document.getElementById('chapterFrame').contentDocument.title"
                val before = Reader.js(scenario, frameTitle)
                assertEquals("Mischief", before)
                Reader.clickInChapter(scenario, "p")
                Reader.js(scenario, "Array.prototype.forEach.call(document.getElementById('chapterFrame')" +
                    ".contentDocument.querySelectorAll('a:not([data-leanbook-link=external])'),function(a){a.click()})")
                android.os.SystemClock.sleep(500)
                assertEquals(before, Reader.js(scenario, frameTitle))
                assertEquals("LeanBook", Reader.js(scenario, "document.title"))
                // The page never left its address.
                val url = Reader.js(scenario, "location.href") as String
                assertTrue(url, url.startsWith(origin + "reader.html"))
                // The box that tries to cover the reader stays inside the chapter.
                assertEquals(true, Reader.js(scenario, "(function(){var b=document.getElementById('settingsButton')" +
                    ".getBoundingClientRect();var n=document.elementFromPoint(b.left+b.width/2,b.top+b.height/2);" +
                    "return Boolean(n&&n.closest('#chrome'))})()"))
                // Every request that left the origin was refused.
                for (blocked in Reader.onActivity(scenario) { it.blockedRequests.toList() }) {
                    assertFalse(blocked, blocked.startsWith(origin))
                }
                // A web link opens only through Android's chooser, after the tap.
                assertNull(chooser)
                Reader.clickInChapter(scenario, "a[data-leanbook-link='external']")
                Reader.waitUntil("the chooser") { chooser != null }
                @Suppress("DEPRECATION")
                val view = chooser!!.getParcelableExtra<Intent>(Intent.EXTRA_INTENT)
                assertNotNull(view)
                assertEquals(Intent.ACTION_VIEW, view!!.action)
                assertEquals("http://127.0.0.1:9/page.html", view.dataString)
                // The rest of the book reads.
                Reader.click(scenario, "#nextChapter")
                Reader.waitFor(scenario, "document.getElementById('chapterFrame').contentDocument.title === 'After'")
                Reader.waitForBook(scenario)
                assertTrue(Reader.chapterText(scenario).contains("Still here."))
            }
        } finally {
            Reader.instrumentation.removeMonitor(monitor)
        }
    }
}
