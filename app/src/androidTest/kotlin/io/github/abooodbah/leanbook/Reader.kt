package io.github.abooodbah.leanbook

import android.app.Activity
import android.app.Instrumentation
import android.content.Intent
import android.net.Uri
import android.os.SystemClock
import android.view.MotionEvent
import androidx.test.core.app.ActivityScenario
import androidx.test.platform.app.InstrumentationRegistry
import java.io.File
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit
import org.json.JSONObject
import org.json.JSONTokener
import org.junit.Assert.fail

/** Helpers for driving the app and its reader page from instrumented tests. */
object Reader {
    val instrumentation: Instrumentation = InstrumentationRegistry.getInstrumentation()
    val context = instrumentation.targetContext!!

    const val EPUB = "application/epub+zip"

    fun viewIntent(uri: Uri, type: String = EPUB): Intent =
        Intent(Intent.ACTION_VIEW)
            .setDataAndType(uri, type)
            .setClass(context, MainActivity::class.java)
            .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)

    /** Opens a generated book as a file manager would: a file that can seek. */
    fun open(name: String): ActivityScenario<MainActivity> =
        ActivityScenario.launch(viewIntent(BookProvider.file(name)))

    /** Opens a generated book through a pipe, as many mail and cloud apps give files. */
    fun openPipe(name: String): ActivityScenario<MainActivity> =
        ActivityScenario.launch(viewIntent(BookProvider.pipe(name)))

    /** Clears the app's saved places, bookmarks and settings, so each test starts the same. */
    fun forgetEverything() {
        listOf("bookmarks.txt", "bookmarks-damaged.txt").forEach { File(context.noBackupFilesDir, it).delete() }
        File(context.noBackupFilesDir, MainActivity.PLACES_FILE).delete()
        context.getSharedPreferences(MainActivity.PREFERENCES, Activity.MODE_PRIVATE).edit().clear().commit()
    }

    /**
     * Delivers [intent] as Open with does while the app is open. The app
     * keeps the new intent; afterwards the activity gets its first intent
     * back, because ActivityScenario finds its activity by that intent and
     * could not close it otherwise.
     */
    fun newIntent(scenario: ActivityScenario<MainActivity>, intent: Intent) {
        scenario.onActivity { activity ->
            val first = activity.intent
            instrumentation.callActivityOnNewIntent(activity, intent)
            activity.intent = first
        }
    }

    fun <T> onActivity(scenario: ActivityScenario<MainActivity>, read: (MainActivity) -> T): T {
        var value: T? = null
        scenario.onActivity { value = read(it) }
        @Suppress("UNCHECKED_CAST")
        return value as T
    }

    /** Runs [script] in the page and returns its result decoded from JSON. */
    fun js(scenario: ActivityScenario<MainActivity>, script: String): Any? {
        val latch = CountDownLatch(1)
        var result: String? = null
        scenario.onActivity { activity ->
            val view = activity.webViewForTest
            if (view == null) {
                latch.countDown()
            } else {
                view.evaluateJavascript(script) { value ->
                    result = value
                    latch.countDown()
                }
            }
        }
        if (!latch.await(15, TimeUnit.SECONDS)) fail("script timed out: $script")
        // evaluateJavascript gives JSON; JSON null comes back as JSONObject.NULL.
        return result?.let { JSONTokener(it).nextValue() }?.takeIf { it != JSONObject.NULL }
    }

    fun waitFor(scenario: ActivityScenario<MainActivity>, condition: String, timeoutMs: Long = 30_000) {
        val deadline = SystemClock.uptimeMillis() + timeoutMs
        while (SystemClock.uptimeMillis() < deadline) {
            if (js(scenario, "Boolean($condition)") == true) return
            SystemClock.sleep(100)
        }
        fail("timed out waiting for $condition; state: " + js(scenario, STATE))
    }

    fun waitUntil(what: String, timeoutMs: Long = 15_000, state: () -> String = { "" }, condition: () -> Boolean) {
        val deadline = SystemClock.uptimeMillis() + timeoutMs
        while (SystemClock.uptimeMillis() < deadline) {
            if (condition()) return
            SystemClock.sleep(100)
        }
        fail("timed out waiting for $what" + state().let { if (it.isEmpty()) "" else "; state: $it" })
    }

    /** The reader shows a book and its chapter frame has loaded. */
    fun waitForBook(scenario: ActivityScenario<MainActivity>, timeoutMs: Long = 45_000) =
        waitFor(scenario, "$BOOK_SHOWN && $CHAPTER_LOADED", timeoutMs)

    /** The error page for a book that could not be opened. */
    fun waitForError(scenario: ActivityScenario<MainActivity>) =
        waitFor(scenario, "!document.getElementById('statePane').hidden && " +
            "document.getElementById('statePane').dataset.state === 'fallback'")

    fun waitForEmpty(scenario: ActivityScenario<MainActivity>) =
        waitFor(scenario, "document.documentElement.dataset.renderState === 'empty'")

    fun text(scenario: ActivityScenario<MainActivity>, selector: String): String? =
        js(scenario, "(function(){var n=document.querySelector(${JSONObject.quote(selector)});return n?n.textContent:null})()")
            as? String

    /** Text of the chapter on screen. */
    fun chapterText(scenario: ActivityScenario<MainActivity>): String =
        js(scenario, "(function(){var d=document.getElementById('chapterFrame').contentDocument;" +
            "return d&&d.body?d.body.textContent:''})()") as? String ?: ""

    /** The spine index the reader shows. */
    fun spine(scenario: ActivityScenario<MainActivity>): Int =
        (js(scenario, "Number(document.getElementById('readerPane').dataset.spine)") as Number).toInt()

    fun chapterLines(scenario: ActivityScenario<MainActivity>): List<String> =
        onActivity(scenario) { it.chapterLines.toList() }

    fun waitForChapterLine(scenario: ActivityScenario<MainActivity>, line: String) =
        waitUntil("chapter line \"$line\"; lines: ${chapterLines(scenario)}") { line in chapterLines(scenario) }

    /** Clicks [selector] in the chapter frame, as a tap does. */
    fun clickInChapter(scenario: ActivityScenario<MainActivity>, selector: String) {
        val clicked = js(scenario, "(function(){var d=document.getElementById('chapterFrame').contentDocument;" +
            "var n=d&&d.querySelector(${JSONObject.quote(selector)});if(!n)return false;n.click();return true})()")
        if (clicked != true) fail("nothing to click at $selector")
    }

    fun click(scenario: ActivityScenario<MainActivity>, selector: String) {
        val clicked = js(scenario, "(function(){var n=document.querySelector(${JSONObject.quote(selector)});" +
            "if(!n)return false;n.click();return true})()")
        if (clicked != true) fail("nothing to click at $selector")
    }

    /** Presses back as the system does: the callback on Android 13 and later, onBackPressed before. */
    fun back(scenario: ActivityScenario<MainActivity>) {
        instrumentation.sendKeyDownUpSync(android.view.KeyEvent.KEYCODE_BACK)
        instrumentation.waitForIdleSync()
        SystemClock.sleep(300)
    }

    /** A finger swipe up across the middle of the WebView, as a reader scrolls. */
    fun swipeUp(scenario: ActivityScenario<MainActivity>) = drag(scenario, 0.5f, 0.75f, 0.5f, 0.25f)

    /**
     * A finger swipe to the side across the middle of the WebView, as a
     * reader turns a page: [leftward] moves the finger from right to left.
     */
    fun swipeSideways(scenario: ActivityScenario<MainActivity>, leftward: Boolean) =
        if (leftward) drag(scenario, 0.8f, 0.5f, 0.2f, 0.5f) else drag(scenario, 0.2f, 0.5f, 0.8f, 0.5f)

    /** A tap at a point of the WebView, given as fractions of its width and height. */
    fun tap(scenario: ActivityScenario<MainActivity>, x: Float, y: Float = 0.5f) {
        val (left, top, size) = webViewBox(scenario)
        val down = SystemClock.uptimeMillis()
        val atX = left + size.first * x
        val atY = top + size.second * y
        touch(MotionEvent.ACTION_DOWN, down, down, atX, atY)
        touch(MotionEvent.ACTION_UP, down, down + 50, atX, atY)
        instrumentation.waitForIdleSync()
    }

    /**
     * Waits until the page as it is now has been drawn on the screen. A
     * swipe made before that reached neither the chapter nor the page
     * around it on a slow emulator (#5): no touch event arrived at all.
     */
    fun waitForDrawn(scenario: ActivityScenario<MainActivity>) {
        val drawn = CountDownLatch(1)
        scenario.onActivity { activity ->
            activity.webViewForTest!!.postVisualStateCallback(
                0,
                object : android.webkit.WebView.VisualStateCallback() {
                    override fun onComplete(requestId: Long) = drawn.countDown()
                },
            )
        }
        if (!drawn.await(30, TimeUnit.SECONDS)) fail("the WebView did not draw the page within 30 s")
        instrumentation.waitForIdleSync()
    }

    private fun webViewBox(scenario: ActivityScenario<MainActivity>): Triple<Int, Int, Pair<Int, Int>> {
        waitForDrawn(scenario)
        val location = IntArray(2)
        var width = 0
        var height = 0
        scenario.onActivity {
            val view = it.webViewForTest!!
            view.getLocationOnScreen(location)
            width = view.width
            height = view.height
        }
        return Triple(location[0], location[1], width to height)
    }

    private fun drag(scenario: ActivityScenario<MainActivity>, fromX: Float, fromY: Float, toX: Float, toY: Float) {
        val (left, top, size) = webViewBox(scenario)
        val startX = left + size.first * fromX
        val startY = top + size.second * fromY
        val endX = left + size.first * toX
        val endY = top + size.second * toY
        val down = SystemClock.uptimeMillis()
        touch(MotionEvent.ACTION_DOWN, down, down, startX, startY)
        val steps = 12
        for (step in 1..steps) {
            touch(
                MotionEvent.ACTION_MOVE, down, down + step * 10L,
                startX + (endX - startX) * step / steps, startY + (endY - startY) * step / steps,
            )
        }
        touch(MotionEvent.ACTION_UP, down, down + (steps + 1) * 10L, endX, endY)
        instrumentation.waitForIdleSync()
    }

    /** Opens the settings sheet with its button. */
    fun openSettings(scenario: ActivityScenario<MainActivity>) {
        click(scenario, "#settingsButton")
        waitFor(scenario, "!document.getElementById('settingsPanel').hidden")
    }

    /** Presses a button of the settings sheet that sets a reading option, as the desktop names it. */
    fun chooseReading(scenario: ActivityScenario<MainActivity>, name: String, value: String) =
        click(scenario, "#settingsPanel [data-reading='$name'][data-value='$value']")

    fun prefs() = context.getSharedPreferences(MainActivity.PREFERENCES, Activity.MODE_PRIVATE)

    /** Waits until the app has saved [value] under the desktop's setting [name]. */
    fun waitForSetting(name: String, value: String) =
        waitUntil("$name saved as $value", state = { prefs().getString(name, null).toString() }) {
            prefs().getString(name, null) == value
        }

    /** The paged view's page shown, from 0, and how many the chapter has. */
    fun page(scenario: ActivityScenario<MainActivity>): Pair<Int, Int> {
        val pane = "document.getElementById('readerPane').dataset"
        val page = (js(scenario, "Number($pane.page || -1)") as Number).toInt()
        val pages = (js(scenario, "Number($pane.pages || 0)") as Number).toInt()
        return page to pages
    }

    private fun touch(action: Int, down: Long, time: Long, x: Float, y: Float) {
        val event = MotionEvent.obtain(down, time, action, x, y, 0)
        try {
            instrumentation.sendPointerSync(event)
        } finally {
            event.recycle()
        }
    }

    const val BOOK_SHOWN = "!document.getElementById('readerPane').hidden"
    const val CHAPTER_LOADED = "(function(){var d=document.getElementById('chapterFrame').contentDocument;" +
        "return Boolean(d&&d.body&&d.URL.indexOf('/book/')>0&&document.getElementById('docScroller')" +
        ".getAttribute('aria-busy')!=='true')})()"

    private const val STATE =
        "JSON.stringify({render: document.documentElement.dataset.renderState," +
            " state: (document.getElementById('statePane')||{dataset:{}}).dataset.state," +
            " title: (document.getElementById('stateTitle')||{}).textContent," +
            " message: (document.getElementById('stateMessage')||{}).textContent," +
            " readerHidden: (document.getElementById('readerPane')||{}).hidden," +
            " spine: (document.getElementById('readerPane')||{dataset:{}}).dataset.spine," +
            " place: (document.getElementById('readerPane')||{dataset:{}}).dataset.place," +
            " scrollTop: (document.getElementById('docScroller')||{}).scrollTop," +
            " scrollHeight: (document.getElementById('docScroller')||{}).scrollHeight})"
}
