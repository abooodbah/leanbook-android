package io.github.abooodbah.leanbook

import android.annotation.SuppressLint
import android.app.Activity
import android.content.ActivityNotFoundException
import android.content.ComponentName
import android.content.Intent
import android.content.SharedPreferences
import android.content.pm.ApplicationInfo
import android.content.res.Configuration
import android.content.res.Resources
import android.graphics.Color
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.os.ParcelFileDescriptor
import android.os.SystemClock
import android.provider.OpenableColumns
import android.system.Os
import android.system.OsConstants
import android.util.Log
import android.view.Gravity
import android.view.View
import android.view.ViewGroup.LayoutParams.MATCH_PARENT
import android.view.WindowInsets
import android.view.WindowInsetsController
import android.webkit.ConsoleMessage
import android.webkit.GeolocationPermissions
import android.webkit.PermissionRequest
import android.webkit.RenderProcessGoneDetail
import android.webkit.WebChromeClient
import android.webkit.WebMessage
import android.webkit.WebMessagePort
import android.webkit.WebResourceRequest
import android.webkit.WebResourceResponse
import android.webkit.WebSettings
import android.webkit.WebView
import android.webkit.WebViewClient
import android.widget.FrameLayout
import android.widget.TextView
import android.window.OnBackInvokedCallback
import android.window.OnBackInvokedDispatcher
import java.io.ByteArrayInputStream
import java.io.File
import java.io.IOException
import java.io.InputStream
import java.io.OutputStream
import java.util.Locale
import java.util.concurrent.CopyOnWriteArrayList
import java.util.concurrent.ExecutorService
import java.util.concurrent.Executors
import java.util.concurrent.TimeUnit
import java.util.concurrent.locks.ReentrantLock
import kotlin.concurrent.withLock
import kotlin.math.roundToInt
import org.json.JSONException
import org.json.JSONObject

/**
 * Shows one EPUB book in the desktop reader page. Books arrive through VIEW
 * and SEND intents or the Open button; the app reads them with the grant that
 * came with them and never writes to them. The desktop's C++ core opens the
 * book, serves its parts and answers every request by the desktop's rules
 * (docs/SPEC.md).
 */
class MainActivity : Activity() {
    // Milliseconds from creation to each step of the first book, for
    // scripts/measure.sh. Each step is logged once per activity.
    private val createdAt = SystemClock.uptimeMillis()
    private val phases = HashSet<String>()

    private fun phase(name: String) {
        if (phases.add(name)) Log.i(TIMING, "phase $name ${SystemClock.uptimeMillis() - createdAt} ms")
    }

    private lateinit var root: FrameLayout
    private lateinit var prefs: SharedPreferences
    private lateinit var library: BookLibrary
    private lateinit var bookmarkFile: BookmarkFile
    private val main = Handler(Looper.getMainLooper())

    // Opening books and Find run here, one at a time, in order.
    private val worker: ExecutorService = Executors.newSingleThreadExecutor()

    // The places and bookmarks files are written here, so a slow disk never
    // holds up the page.
    private val writer: ExecutorService = Executors.newSingleThreadExecutor()

    private var webView: WebView? = null
    private var port: WebMessagePort? = null
    private var portPosted = false
    private var readerReady = false
    private var pageUrl = ""

    /** The book on screen, read again if the page has to start over. */
    private var source: Uri? = null
    private var loads = 0

    @Volatile
    private var loading = false

    // What the start script gives the page (startScript). The book is taken
    // from the thread that opened it, before the main thread hears of it.
    private val startLock = ReentrantLock()
    private val bookOpened = startLock.newCondition()
    private var opened: String? = null
    private var given: String? = null

    /** The last "book" or "bookError" message the page has not had yet. */
    private var pendingMessage: String? = null

    private var drawnReported = false

    /** The app's own strings in the interface language. */
    private lateinit var strings: Resources

    // Back: the page decides (android-host.js) and says when it has nothing
    // to go back to.
    private var backCallback: Any? = null
    private var backAsked = false
    private var leaving = false

    /** Every request the WebView made that was refused. Read by the instrumented tests. */
    internal val blockedRequests = CopyOnWriteArrayList<String>()

    /** The desktop's test line for each chapter shown. Read by the instrumented tests. */
    internal val chapterLines = CopyOnWriteArrayList<String>()

    /** The book the file picker gave last. Read by the instrumented tests. */
    internal var pickedForTest: Uri? = null
        private set

    /** Whether the page started from the start script. Read by the instrumented tests. */
    internal var startedForTest = false
        private set

    internal val webViewForTest: WebView? get() = webView

    internal val libraryForTest: BookLibrary get() = library

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        prefs = getSharedPreferences(PREFERENCES, MODE_PRIVATE)
        library = BookLibrary()
        // The saved settings, each checked by the desktop's rules.
        for ((name, _) in library.settings()) {
            prefs.getString(name, null)?.let { library.setSetting(name, it) }
        }
        strings = localized()
        loadPlaces()
        bookmarkFile = BookmarkFile(noBackupFilesDir)
        bookmarkFile.read()?.let(library::loadBookmarks)
        clearCopies()

        root = FrameLayout(this)
        setContentView(root)
        layOutEdgeToEdge()
        applyBarColors()

        // Open the file while the WebView starts; creating the WebView is the
        // slowest part of a cold start.
        val restored = savedInstanceState?.getString(STATE_URI)?.let(Uri::parse)
        if (restored != null) open(restored) else openFrom(intent)

        try {
            createWebView()
            phase("webview created")
        } catch (error: RuntimeException) {
            // Thrown when the WebView provider is missing or being updated.
            showWebViewMissing()
        }
    }

    override fun onNewIntent(intent: Intent) {
        super.onNewIntent(intent)
        setIntent(intent)
        openFrom(intent)
    }

    override fun onSaveInstanceState(outState: Bundle) {
        super.onSaveInstanceState(outState)
        source?.let { outState.putString(STATE_URI, it.toString()) }
    }

    override fun onResume() {
        super.onResume()
        leaving = false
        if (readerReady) registerBack()
    }

    // The system's light and dark switch arrives here too (uiMode in the
    // manifest), so the book, the page and the place stay; only the colours
    // of System follow.
    override fun onConfigurationChanged(newConfig: Configuration) {
        super.onConfigurationChanged(newConfig)
        applyBarColors()
        send(systemSchemeMessage())
    }

    override fun onDestroy() {
        worker.shutdownNow()
        // Messages the page sent just before this can still be queued on the
        // main thread. Dropping the port first makes them no-ops.
        readerReady = false
        port?.close()
        port = null
        webView?.destroy()
        // After the bookmarks and places asked for before this.
        writer.execute(library::close)
        writer.shutdown()
        super.onDestroy()
    }

    @Deprecated("Activity result API from the platform; AndroidX is not used.")
    override fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        @Suppress("DEPRECATION")
        super.onActivityResult(requestCode, resultCode, data)
        val uri = data?.data
        if (requestCode == REQUEST_OPEN && resultCode == RESULT_OK && uri != null) {
            pickedForTest = uri
            open(uri)
        }
    }

    // Opening books

    private fun openFrom(intent: Intent?) {
        val uri = when (intent?.action) {
            Intent.ACTION_VIEW -> intent.data
            Intent.ACTION_SEND -> sharedStream(intent)
            else -> null
        }
        if (uri != null) open(uri)
    }

    private fun sharedStream(intent: Intent): Uri? =
        if (Build.VERSION.SDK_INT >= 33) {
            intent.getParcelableExtra(Intent.EXTRA_STREAM, Uri::class.java)
        } else {
            @Suppress("DEPRECATION")
            intent.getParcelableExtra(Intent.EXTRA_STREAM)
        }

    private fun open(uri: Uri) {
        source = uri
        val load = ++loads
        startLock.withLock {
            opened = null
            loading = true
        }
        worker.execute {
            val message = String(read(uri), Charsets.UTF_8)
            startLock.withLock {
                if (load == loads) opened = message
                bookOpened.signalAll()
            }
            main.post {
                if (isDestroyed) return@post
                if (load != loads) {
                    // A later book was asked for meanwhile; this one is not shown.
                    tabOf(message)?.let(library::close)
                    return@post
                }
                loading = false
                phase("book opened")
                show(message)
            }
        }
    }

    private fun show(message: String) {
        val alreadyGiven = startLock.withLock { given }
        if (readerReady) {
            if (message !== alreadyGiven) send(message)
        } else {
            // A book the page never saw is closed in the core.
            pendingMessage?.takeIf { it !== alreadyGiven }?.let(::tabOf)?.let(library::close)
            pendingMessage = message
        }
    }

    /**
     * android-start.js: the messages the page otherwise gets after "ready",
     * once its port is there. Asked for on a WebView thread, last of the
     * page's files. The book is nearly always open by then; if not, this
     * waits a moment for it, and then leaves it all to "ready".
     */
    private fun startScript(): ByteArray {
        val book = startLock.withLock {
            val deadline = SystemClock.uptimeMillis() + START_WAIT_MS
            while (loading && opened == null) {
                val left = deadline - SystemClock.uptimeMillis()
                if (left <= 0) break
                bookOpened.await(left, TimeUnit.MILLISECONDS)
            }
            given = opened ?: if (loading) null else EMPTY
            given
        }
        val messages = if (book == null) {
            "null"
        } else {
            listOf(
                library.hostMessage(versionName(), systemLanguage()), library.themeMessage, systemSchemeMessage(),
                library.readingMessage, book,
            ).joinToString(",", "[", "]")
        }
        val template = assets.open("$ASSET_ROOT$START_SCRIPT").use { String(it.readBytes(), Charsets.UTF_8) }
        return template.replace("(MESSAGES)", "($messages)").toByteArray(Charsets.UTF_8)
    }

    /** Runs on the worker. Returns the reader's "book" or "bookError" message. */
    private fun read(uri: Uri): ByteArray {
        val name = displayName(uri)
        // Only content URIs carry a grant from the sending app. Paths and
        // other schemes would read with this app's own access instead.
        if (uri.scheme != "content") return BookLibrary.openFailedMessage(name)
        val descriptor = try {
            contentResolver.openFileDescriptor(uri, "r")
        } catch (error: Exception) {
            // FileNotFoundException, SecurityException and other provider failures.
            null
        } ?: return BookLibrary.openFailedMessage(name)
        return descriptor.use {
            if (isRegularFile(it)) library.open(it.fd, name) else readCopy(it, name)
        }
    }

    private fun isRegularFile(descriptor: ParcelFileDescriptor): Boolean = try {
        OsConstants.S_ISREG(Os.fstat(descriptor.fileDescriptor).st_mode)
    } catch (error: Exception) {
        false
    }

    /**
     * A pipe cannot seek, so the stream is copied into the app's cache folder,
     * up to one byte past the core's 2 GiB limit, and the core reads the copy.
     * The copy is deleted as soon as the core holds it open: the core keeps
     * its own descriptor, so it can still read the book, and no copy is left
     * behind (docs/SPEC.md section 4).
     */
    private fun readCopy(descriptor: ParcelFileDescriptor, name: String): ByteArray {
        val folder = File(cacheDir, COPY_FOLDER).apply { mkdirs() }
        var copy: File? = null
        return try {
            val file = File.createTempFile("book", ".epub", folder)
            copy = file
            val copied = ParcelFileDescriptor.AutoCloseInputStream(descriptor.dup()).use { input ->
                file.outputStream().use { output -> copyAtMost(input, output, MAXIMUM_BOOK_BYTES + 1) }
            }
            if (copied > MAXIMUM_BOOK_BYTES) {
                library.openOversized(name, copied)
            } else {
                ParcelFileDescriptor.open(file, ParcelFileDescriptor.MODE_READ_ONLY).use { library.open(it.fd, name) }
            }
        } catch (error: IOException) {
            BookLibrary.openFailedMessage(name)
        } finally {
            copy?.delete()
        }
    }

    private fun copyAtMost(input: InputStream, output: OutputStream, limit: Long): Long {
        val buffer = ByteArray(256 * 1024)
        var total = 0L
        while (total < limit) {
            val read = input.read(buffer, 0, minOf(buffer.size.toLong(), limit - total).toInt())
            if (read < 0) break
            output.write(buffer, 0, read)
            total += read
        }
        return total
    }

    /** Copies left by a run that stopped while copying. */
    private fun clearCopies() {
        File(cacheDir, COPY_FOLDER).listFiles()?.forEach { it.delete() }
    }

    private fun displayName(uri: Uri): String {
        val queried = try {
            contentResolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)?.use { cursor ->
                val index = cursor.getColumnIndex(OpenableColumns.DISPLAY_NAME)
                if (index >= 0 && cursor.moveToFirst() && !cursor.isNull(index)) cursor.getString(index) else null
            }
        } catch (error: Exception) {
            null
        }
        return queried?.takeIf { it.isNotBlank() }
            ?: uri.lastPathSegment?.substringAfterLast('/')?.takeIf { it.isNotBlank() }
            ?: ""
    }

    // Places (docs/SPEC.md section 5)

    private fun placesFile() = File(noBackupFilesDir, PLACES_FILE)

    private fun loadPlaces() {
        val file = placesFile()
        val bytes = try {
            if (file.isFile && file.length() <= MAXIMUM_PLACES_BYTES) file.readBytes() else null
        } catch (error: IOException) {
            null
        }
        bytes?.let(library::loadPlaces)
    }

    /** Written whole each time to a new file that then replaces the old one. */
    private fun savePlaces() {
        val text = library.placesText()
        val file = placesFile()
        writer.execute {
            try {
                val next = File(file.parentFile, "$PLACES_FILE.new")
                next.writeBytes(text)
                if (!next.renameTo(file)) next.delete()
            } catch (error: IOException) {
                // The place is kept in memory; the next save tries again.
            }
        }
    }

    /** On the thread that writes, so that the page waits for the file and nothing else does. */
    private fun changeBookmark(add: Boolean, message: JSONObject) {
        val key = message.optString("key")
        val place = message.optString("place")
        val permille = if (add) unsigned(message, "permille")?.toInt() ?: return else 0
        val now = System.currentTimeMillis() / 1000
        writer.execute {
            library.changeBookmarks(add, key, place, permille, now, bookmarkFile)?.let { answer -> main.post { send(answer) } }
        }
    }

    private fun clearBookmarks() = writer.execute {
        val cleared = library.clearBookmarks(bookmarkFile)
        main.post { send("""{"type":"bookmarksCleared","ok":$cleared}""") }
    }

    // The reader page

    private fun createWebView() {
        if (isDebuggable()) WebView.setWebContentsDebuggingEnabled(true)
        val view = WebView(this)
        view.setBackgroundColor(Color.TRANSPARENT)
        with(view.settings) {
            javaScriptEnabled = true
            allowFileAccess = false
            allowContentAccess = false
            domStorageEnabled = false
            setGeolocationEnabled(false)
            setSupportMultipleWindows(false)
            javaScriptCanOpenWindowsAutomatically = false
            mixedContentMode = WebSettings.MIXED_CONTENT_NEVER_ALLOW
            safeBrowsingEnabled = false
            mediaPlaybackRequiresUserGesture = true
            blockNetworkLoads = true
            builtInZoomControls = false
            // The system font size applies to the reader's own text.
            textZoom = (resources.configuration.fontScale * 100).roundToInt()
        }
        view.webViewClient = ReaderClient()
        view.webChromeClient = ReaderChrome(isDebuggable())
        view.setDownloadListener { url, _, _, _, _ -> blockedRequests += url }
        root.addView(view, FrameLayout.LayoutParams(MATCH_PARENT, MATCH_PARENT))
        webView = view
        portPosted = false
        readerReady = false
        startLock.withLock { given = null }
        pageUrl = library.readerUrl(systemLanguage())
        view.loadUrl(pageUrl)
    }

    private inner class ReaderClient : WebViewClient() {
        override fun shouldInterceptRequest(view: WebView, request: WebResourceRequest): WebResourceResponse {
            val url = request.url.toString()
            val routed = library.route(url, request.method == "GET")
            return when (routed?.kind) {
                Routed.ASSET -> try {
                    val body = when (routed.assetPath) {
                        START_SCRIPT -> ByteArrayInputStream(startScript())
                        CONNECT_SCRIPT -> ByteArrayInputStream(ByteArray(0)).also { main.post { connectOnce(view) } }
                        else -> assets.open(ASSET_ROOT + routed.assetPath)
                    }
                    respond(routed.contentType, body, emptyMap())
                } catch (error: IOException) {
                    notFound(emptyMap())
                }
                Routed.BOOK_PART -> {
                    val policy = mapOf("Content-Security-Policy" to HostRules.BOOK_PART_POLICY)
                    if (routed.status == 200) {
                        respond(routed.contentType, ByteArrayInputStream(routed.body), policy)
                    } else {
                        notFound(policy)
                    }
                }
                Routed.NOT_FOUND -> notFound(emptyMap())
                else -> refuse(url)
            }
        }

        // The page handles links itself. A navigation the desktop's rules do
        // not allow is stopped here as well.
        override fun shouldOverrideUrlLoading(view: WebView, request: WebResourceRequest): Boolean {
            val url = request.url.toString()
            if (HostRules.allowedNavigation(url)) return false
            blockedRequests += url
            return true
        }

        override fun onPageStarted(view: WebView, url: String, favicon: android.graphics.Bitmap?) {
            if (url == pageUrl) portPosted = false
        }

        override fun onPageFinished(view: WebView, url: String) {
            if (view === webView && url == pageUrl) {
                phase("page loaded")
                connectOnce(view)
            }
        }

        override fun onRenderProcessGone(view: WebView, detail: RenderProcessGoneDetail): Boolean {
            // Without this the whole app would close. Start a new page and
            // open the book again from its source.
            if (view === webView) {
                root.removeView(view)
                webView = null
                port = null
                readerReady = false
                view.destroy()
                source?.let(::open)
                createWebView()
            }
            return true
        }
    }

    private class ReaderChrome(private val log: Boolean) : WebChromeClient() {
        override fun onConsoleMessage(message: ConsoleMessage): Boolean {
            if (log) Log.d(PAGE_LOG, "${message.messageLevel()} ${message.message()} (${message.lineNumber()})")
            return true
        }

        // Camera, microphone and other permission requests from a page.
        override fun onPermissionRequest(request: PermissionRequest) {
            request.deny()
        }

        override fun onGeolocationPermissionsShowPrompt(origin: String, callback: GeolocationPermissions.Callback) {
            callback.invoke(origin, false, false)
        }
    }

    private fun headers(extra: Map<String, String>): Map<String, String> =
        mapOf("X-Content-Type-Options" to "nosniff", "Cache-Control" to "no-store") + extra

    /** [contentType] as the core writes it, such as "text/html; charset=utf-8". */
    private fun respond(contentType: String, body: InputStream, extra: Map<String, String>): WebResourceResponse {
        val mimeType = contentType.substringBefore(';').trim()
        val charset = contentType.substringAfter("charset=", "").trim().takeIf { it.isNotEmpty() }
        return WebResourceResponse(mimeType, charset, 200, "OK", headers(extra), body)
    }

    private fun notFound(extra: Map<String, String>) =
        WebResourceResponse("text/plain", "utf-8", 404, "Not Found", headers(extra), ByteArrayInputStream(ByteArray(0)))

    private fun refuse(url: String): WebResourceResponse {
        blockedRequests += url
        return WebResourceResponse(
            "text/plain", "utf-8", 403, "Forbidden", headers(emptyMap()), ByteArrayInputStream(ByteArray(0)),
        )
    }

    /** Hands the page its port, when it asks for it or, at the latest, once it has loaded. */
    private fun connectOnce(view: WebView) {
        if (view !== webView || portPosted) return
        portPosted = true
        val (mine, theirs) = view.createWebMessageChannel()
        mine.setWebMessageCallback(
            object : WebMessagePort.WebMessageCallback() {
                override fun onMessage(from: WebMessagePort, message: WebMessage) {
                    if (from === port) message.data?.let(::handleReaderMessage)
                }
            },
            main,
        )
        port = mine
        view.postWebMessage(WebMessage(PORT_MESSAGE, arrayOf(theirs)), Uri.parse(HostRules.ORIGIN))
    }

    private fun send(message: String) {
        if (!readerReady) return
        try {
            port?.postMessage(WebMessage(message))
        } catch (closed: IllegalStateException) {
            // The page went away; the new page asks for everything again.
            readerReady = false
        }
    }

    private fun handleReaderMessage(text: String) {
        val message = try {
            JSONObject(text)
        } catch (error: JSONException) {
            return
        }
        when (message.optString("type")) {
            "started" -> {
                // The page has what startScript gave it; only what changed since is new.
                readerReady = true
                startedForTest = true
                phase("reader ready")
                send(systemSchemeMessage())
                val waiting = pendingMessage
                pendingMessage = null
                if (waiting != null && waiting !== startLock.withLock { given }) send(waiting)
                registerBack()
            }
            "ready" -> {
                readerReady = true
                phase("reader ready")
                val unused = startLock.withLock { given.also { given = null } }
                if (unused != null && unused !== pendingMessage) tabOf(unused)?.let(library::close)
                send(library.hostMessage(versionName(), systemLanguage()))
                send(library.themeMessage)
                send(systemSchemeMessage())
                send(library.readingMessage)
                val waiting = pendingMessage
                pendingMessage = null
                when {
                    waiting != null -> send(waiting)
                    !loading -> send(EMPTY)
                }
                registerBack()
            }
            "rendered" -> {
                phase("rendered")
                reportDrawn()
            }
            "setReading" -> if (library.setReading(message.optString("name"), message.optString("value"))) {
                saveSettings()
            }
            "place" -> {
                val now = System.currentTimeMillis() / 1000
                if (library.setPlace(message.optString("key"), message.optString("place"), now)) savePlaces()
            }
            "clearPlaces" -> {
                library.clearPlaces()
                savePlaces()
                send(PLACES_CLEARED)
            }
            "addBookmark" -> changeBookmark(true, message)
            "removeBookmark" -> changeBookmark(false, message)
            "clearBookmarks" -> clearBookmarks()
            "setTheme" -> if (library.setSetting("Theme", message.optString("theme"))) {
                saveSettings()
                applyBarColors()
            }
            "setLanguage" -> if (library.setSetting("Language", message.optString("language"))) {
                // The page has changed its own words; the app's follow.
                saveSettings()
                strings = localized()
            }
            "open" -> pickBook()
            "chapter" -> unsigned(message, "index")?.let { index ->
                HostRules.chapterLine(index, message.optString("cause"))?.let(chapterLines::add)
            }
            "find" -> {
                val tab = unsigned(message, "tab")
                val id = unsigned(message, "id")
                val query = message.opt("query") as? String
                if (tab != null && id != null && query != null) {
                    worker.execute {
                        val results = String(library.find(tab.toInt(), query, id.toInt()), Charsets.UTF_8)
                        main.post { send(results) }
                    }
                }
            }
            "close" -> unsigned(message, "tab")?.let { library.close(it.toInt()) }
            "activate" -> unsigned(message, "tab")?.let { library.activate(it.toInt()) }
            "openExternal" -> openExternal(message.optString("url"))
            "documentTitle" -> {
                val title = message.optString("title").take(200)
                setTitle(title.ifEmpty { getString(R.string.app_name) })
            }
            "backDone" -> if (backAsked) {
                backAsked = false
                main.removeCallbacks(backTimeout)
                if (!message.optBoolean("handled")) leave()
            }
        }
    }

    /** A whole number from 0 to 2^31 - 1; anything else is not a tab, id or index. */
    private fun unsigned(message: JSONObject, name: String): Long? {
        val number = (message.opt(name) as? Number)?.toDouble() ?: return null
        return if (number >= 0 && number <= Int.MAX_VALUE && number == Math.floor(number)) number.toLong() else null
    }

    private fun tabOf(message: String): Int? = try {
        JSONObject(message).takeIf { it.optString("type") == "book" }?.optInt("tab")
    } catch (error: JSONException) {
        null
    }

    private fun saveSettings() {
        val edit = prefs.edit()
        for ((name, value) in library.settings()) edit.putString(name, value)
        edit.apply()
    }

    private fun reportDrawn() {
        val view = webView ?: return
        if (drawnReported) return
        drawnReported = true
        // Fires once the page's new content is ready to be drawn on screen.
        view.postVisualStateCallback(
            0,
            object : WebView.VisualStateCallback() {
                override fun onComplete(requestId: Long) {
                    phase("drawn")
                    try {
                        reportFullyDrawn()
                    } catch (error: SecurityException) {
                        // Some older builds required a permission for this call.
                    }
                }
            },
        )
    }

    private fun showWebViewMissing() {
        root.removeAllViews()
        val padding = (24 * resources.displayMetrics.density).roundToInt()
        root.addView(
            TextView(this).apply {
                text = strings.getString(R.string.webview_missing)
                gravity = Gravity.CENTER
                textSize = 18f
                setTextColor(getColor(R.color.ink))
                setPadding(padding, padding, padding, padding)
            },
            FrameLayout.LayoutParams(MATCH_PARENT, MATCH_PARENT),
        )
    }

    // Commands from the page

    private fun pickBook() {
        val pick = Intent(Intent.ACTION_OPEN_DOCUMENT)
            .addCategory(Intent.CATEGORY_OPENABLE)
            .setType("*/*")
            .putExtra(Intent.EXTRA_MIME_TYPES, PICKER_TYPES)
        try {
            @Suppress("DEPRECATION")
            startActivityForResult(pick, REQUEST_OPEN)
        } catch (error: ActivityNotFoundException) {
            send(status(strings.getString(R.string.no_file_picker), "error"))
        }
    }

    /**
     * A web link from a book opens in another app, only after a tap in the
     * reader, and only once the desktop's NormalizeExternalLink accepts it.
     */
    private fun openExternal(url: String) {
        val link = HostRules.externalLink(url) ?: return
        val view = Intent(Intent.ACTION_VIEW, Uri.parse(link)).addCategory(Intent.CATEGORY_BROWSABLE)
        val chooser = Intent.createChooser(view, null)
            .putExtra(Intent.EXTRA_EXCLUDE_COMPONENTS, arrayOf(ComponentName(this, MainActivity::class.java)))
        try {
            startActivity(chooser)
        } catch (error: ActivityNotFoundException) {
            send(status(strings.getString(R.string.no_app_for_link), "warning"))
        }
    }

    private fun status(message: String, tone: String): String =
        JSONObject().put("type", "status").put("message", message).put("tone", tone).toString()

    // Back

    private val backTimeout = Runnable {
        // The page did not answer: it is busy or gone, so back leaves.
        if (backAsked) {
            backAsked = false
            leave()
        }
    }

    private fun askPageBack() {
        if (backAsked) return
        backAsked = true
        send(BACK)
        main.postDelayed(backTimeout, BACK_TIMEOUT_MS)
    }

    private fun registerBack() {
        if (Build.VERSION.SDK_INT < 33 || backCallback != null) return
        val callback = OnBackInvokedCallback { if (readerReady) askPageBack() else leave() }
        onBackInvokedDispatcher.registerOnBackInvokedCallback(OnBackInvokedDispatcher.PRIORITY_DEFAULT, callback)
        backCallback = callback
    }

    /** What back does with nothing left on the page: the system's own back. */
    private fun leave() {
        if (Build.VERSION.SDK_INT >= 33) {
            (backCallback as OnBackInvokedCallback?)?.let(onBackInvokedDispatcher::unregisterOnBackInvokedCallback)
            backCallback = null
        }
        leaving = true
        @Suppress("DEPRECATION")
        onBackPressed()
    }

    // Android 13 and later call the OnBackInvokedCallback, never this, while
    // it is registered; earlier versions call this.
    @SuppressLint("GestureBackNavigation")
    @Deprecated("Back before Android 13; later versions use the callback in registerBack.")
    override fun onBackPressed() {
        if (!leaving && readerReady) {
            askPageBack()
        } else {
            @Suppress("DEPRECATION")
            super.onBackPressed()
        }
    }

    // Language

    /**
     * The language Android picks for the app from the phone's languages, as
     * the page names it, so the page and the app's own strings agree.
     */
    private fun systemLanguage(): String = resources.getString(R.string.interface_language)

    /** Resources for the app's own strings in the chosen language, or the phone's. */
    private fun localized(): Resources {
        val language = library.interfaceLanguage(systemLanguage())
        if (language == systemLanguage()) return resources
        val config = Configuration(resources.configuration)
        config.setLocale(Locale.forLanguageTag(language))
        return createConfigurationContext(config).resources
    }

    // Window

    private fun layOutEdgeToEdge() {
        if (Build.VERSION.SDK_INT < 30) return
        // Android 15 and later always draw behind the bars; doing the same from
        // Android 11 keeps one code path for insets and the keyboard.
        window.setDecorFitsSystemWindows(false)
        root.setOnApplyWindowInsetsListener { view, insets ->
            val bars = insets.getInsets(
                WindowInsets.Type.systemBars() or WindowInsets.Type.displayCutout() or WindowInsets.Type.ime(),
            )
            view.setPadding(bars.left, bars.top, bars.right, bars.bottom)
            WindowInsets.CONSUMED
        }
    }

    private fun isNight(): Boolean =
        resources.configuration.uiMode and Configuration.UI_MODE_NIGHT_MASK == Configuration.UI_MODE_NIGHT_YES

    /** For android-host.js: whether the system is dark, which System shows. */
    private fun systemSchemeMessage(): String = """{"type":"systemScheme","dark":${isNight()}}"""

    @Suppress("DEPRECATION")
    private fun applyBarColors() {
        val colors = Themes.colors(library.themeName, isNight())
        val surface = colors.surface
        root.setBackgroundColor(surface)
        window.statusBarColor = surface
        window.navigationBarColor = surface
        if (Build.VERSION.SDK_INT >= 30) {
            val light = WindowInsetsController.APPEARANCE_LIGHT_STATUS_BARS or
                WindowInsetsController.APPEARANCE_LIGHT_NAVIGATION_BARS
            window.insetsController?.setSystemBarsAppearance(if (colors.dark) 0 else light, light)
        } else {
            val light = View.SYSTEM_UI_FLAG_LIGHT_STATUS_BAR or View.SYSTEM_UI_FLAG_LIGHT_NAVIGATION_BAR
            val flags = window.decorView.systemUiVisibility
            window.decorView.systemUiVisibility = if (colors.dark) flags and light.inv() else flags or light
        }
    }

    private fun versionName(): String = try {
        packageManager.getPackageInfo(packageName, 0).versionName ?: ""
    } catch (error: Exception) {
        ""
    }

    private fun isDebuggable() = applicationInfo.flags and ApplicationInfo.FLAG_DEBUGGABLE != 0

    internal companion object {
        const val PREFERENCES = "reader"
        const val TIMING = "LeanBookTiming"
        const val PAGE_LOG = "LeanBookPage"
        const val STATE_URI = "book"
        const val REQUEST_OPEN = 1
        const val ASSET_ROOT = "reader/"
        const val PLACES_FILE = "places.txt"
        const val COPY_FOLDER = "copies"
        const val PORT_MESSAGE = "leanbook-port"

        /** Files the app answers itself, for android-host.js. */
        const val START_SCRIPT = "android-start.js"
        const val CONNECT_SCRIPT = "android-connect.js"

        /** How long the start script waits for a book that is still being opened. */
        const val START_WAIT_MS = 300L

        /** The core's limit for one book (core/Limits.h). */
        const val MAXIMUM_BOOK_BYTES = 2L * 1024 * 1024 * 1024

        /** The core reads at most this much of the places file (core/Places.h). */
        const val MAXIMUM_PLACES_BYTES = 256L * 1024

        const val BACK_TIMEOUT_MS = 1000L

        const val EMPTY = """{"type":"empty"}"""
        const val PLACES_CLEARED = """{"type":"placesCleared"}"""

        /** For android-host.js: back was pressed. It answers {"type":"backDone","handled":...}. */
        const val BACK = """{"type":"androidBack"}"""

        /** EPUB books, and files some apps label only as generic data. */
        val PICKER_TYPES = arrayOf("application/epub+zip", "application/octet-stream")
    }
}
