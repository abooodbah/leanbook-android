package io.github.abooodbah.leanbook

import java.io.Closeable
import java.util.concurrent.locks.ReentrantReadWriteLock
import kotlin.concurrent.read
import kotlin.concurrent.write

/**
 * The desktop app's C++ core (app/src/main/cpp). Strings cross as UTF-8 byte
 * arrays, so what the core writes reaches the page byte for byte. Use it
 * through [BookLibrary].
 */
object BookCore {
    init {
        System.loadLibrary("leanbook")
    }

    @JvmStatic external fun create(): Long
    @JvmStatic external fun destroy(handle: Long)
    @JvmStatic external fun open(handle: Long, descriptor: Int, displayName: ByteArray): ByteArray
    @JvmStatic external fun openFailed(displayName: ByteArray): ByteArray
    @JvmStatic external fun activate(handle: Long, tab: Int): Boolean
    @JvmStatic external fun close(handle: Long, tab: Int)
    @JvmStatic external fun count(handle: Long): Int
    @JvmStatic external fun find(handle: Long, tab: Int, query: ByteArray, id: Int): ByteArray
    @JvmStatic external fun serve(handle: Long, pathOnOrigin: ByteArray): ServedPart?
    @JvmStatic external fun loadPlaces(handle: Long, text: ByteArray)
    @JvmStatic external fun placesText(handle: Long): ByteArray
    @JvmStatic external fun setPlace(handle: Long, key: ByteArray, place: ByteArray, seconds: Long): Boolean
    @JvmStatic external fun clearPlaces(handle: Long)
    @JvmStatic external fun loadBookmarks(handle: Long, text: ByteArray)
    @JvmStatic external fun changeBookmarks(
        handle: Long, add: Boolean, key: ByteArray, place: ByteArray, permille: Int, seconds: Long, file: BookmarkFile,
    ): ByteArray?
    @JvmStatic external fun clearBookmarks(handle: Long, file: BookmarkFile): Boolean
    @JvmStatic external fun openOversized(handle: Long, displayName: ByteArray, size: Long): ByteArray
    @JvmStatic external fun route(handle: Long, url: ByteArray, isGet: Boolean): Routed?
    @JvmStatic external fun origin(): ByteArray
    @JvmStatic external fun bookPartPolicy(): ByteArray
    @JvmStatic external fun allowedNavigation(url: ByteArray): Boolean
    @JvmStatic external fun externalLink(href: ByteArray): ByteArray?
    @JvmStatic external fun chapterLine(index: Long, cause: ByteArray): ByteArray?
    @JvmStatic external fun setSetting(handle: Long, name: ByteArray, value: ByteArray): Boolean
    @JvmStatic external fun setReading(handle: Long, name: ByteArray, value: ByteArray): Boolean
    @JvmStatic external fun settingsText(handle: Long): ByteArray
    @JvmStatic external fun themeName(handle: Long): ByteArray
    @JvmStatic external fun themeMessage(handle: Long): ByteArray
    @JvmStatic external fun readingMessage(handle: Long): ByteArray
    @JvmStatic external fun hostMessage(handle: Long, version: ByteArray, systemLanguage: ByteArray): ByteArray
    @JvmStatic external fun readerUrl(handle: Long, systemLanguage: ByteArray): ByteArray
    @JvmStatic external fun interfaceLanguage(handle: Long, systemLanguage: ByteArray): ByteArray
}

/**
 * How the desktop's host rules answer one request of the page. [kind] is
 * one of the constants below; [assetPath] is set for [ASSET], under the
 * APK's assets/reader folder; [body] for [BOOK_PART] with status 200.
 */
class Routed(val kind: Int, val status: Int, contentType: ByteArray, val body: ByteArray, assetPath: ByteArray) {
    val contentType = String(contentType, Charsets.UTF_8)
    val assetPath = String(assetPath, Charsets.UTF_8)

    companion object {
        const val REFUSED = 0
        const val NOT_FOUND = 1
        const val ASSET = 2
        const val BOOK_PART = 3
    }
}

/** The desktop's rules that need no open book. */
object HostRules {
    val ORIGIN: String = utf8(BookCore.origin())
    val BOOK_PART_POLICY: String = utf8(BookCore.bookPartPolicy())

    fun allowedNavigation(url: String): Boolean = BookCore.allowedNavigation(url.toByteArray(Charsets.UTF_8))

    /** The link to hand to another app, or null when LeanBook must not open it. */
    fun externalLink(href: String): String? = BookCore.externalLink(href.toByteArray(Charsets.UTF_8))?.let(::utf8)

    /** The desktop's test line for a chapter shown, without its newline, or null. */
    fun chapterLine(index: Long, cause: String): String? =
        BookCore.chapterLine(index, cause.toByteArray(Charsets.UTF_8))?.let(::utf8)?.trimEnd('\n')

    private fun utf8(bytes: ByteArray) = String(bytes, Charsets.UTF_8)
}

/**
 * A part as the core serves it. [status] is 200 or 404; [contentType] is the
 * core's, with a charset for text, as UTF-8.
 */
class ServedPart(val status: Int, val contentType: ByteArray, val body: ByteArray)

/**
 * The desktop's Library, PlaceStore and BookmarkStore (core/Library.h,
 * core/Places.h, core/Bookmarks.h): the books open in the app, the remembered
 * places and the bookmarks. Thread safe: WebView
 * threads may still be serving a part when the activity closes this, so a
 * call that comes after [close] finds nothing instead of freed memory.
 */
class BookLibrary : Closeable {
    private val lock = ReentrantReadWriteLock()
    private var handle = BookCore.create()

    private inline fun <T> withHandle(closed: T, call: (Long) -> T): T =
        lock.read { if (handle == 0L) closed else call(handle) }

    /**
     * Opens the book behind [descriptor], which the caller keeps owning and
     * may close afterwards. Returns the reader's "book" or "bookError" message.
     */
    fun open(descriptor: Int, displayName: String): ByteArray {
        val name = displayName.toByteArray(Charsets.UTF_8)
        return withHandle(BookCore.openFailed(name)) { BookCore.open(it, descriptor, name) }
    }

    fun activate(tab: Int): Boolean = withHandle(false) { BookCore.activate(it, tab) }

    fun close(tab: Int) = withHandle(Unit) { BookCore.close(it, tab) }

    val count: Int get() = withHandle(0) { BookCore.count(it) }

    fun find(tab: Int, query: String, id: Int): ByteArray = find(tab, query.toByteArray(Charsets.UTF_8), id)

    fun find(tab: Int, query: ByteArray, id: Int): ByteArray =
        withHandle(ByteArray(0)) { BookCore.find(it, tab, query, id) }

    /** [pathOnOrigin] starts with "book/", as the page asked for it, still percent-encoded. */
    fun serve(pathOnOrigin: String): ServedPart =
        withHandle(null) { BookCore.serve(it, pathOnOrigin.toByteArray(Charsets.UTF_8)) } ?: NOT_SERVED

    fun loadPlaces(text: ByteArray) = withHandle(Unit) { BookCore.loadPlaces(it, text) }

    fun placesText(): ByteArray = withHandle(ByteArray(0)) { BookCore.placesText(it) }

    fun setPlace(key: String, place: String, seconds: Long): Boolean = withHandle(false) {
        BookCore.setPlace(it, key.toByteArray(Charsets.UTF_8), place.toByteArray(Charsets.UTF_8), seconds)
    }

    fun clearPlaces() = withHandle(Unit) { BookCore.clearPlaces(it) }

    fun loadBookmarks(text: ByteArray) = withHandle(Unit) { BookCore.loadBookmarks(it, text) }

    /**
     * Carries out the page's addBookmark ([add]) or removeBookmark, saved in
     * [file] before it counts. Returns the page's answer, or null for a
     * message that breaks the core's rules.
     */
    fun changeBookmarks(add: Boolean, key: String, place: String, permille: Int, seconds: Long, file: BookmarkFile): String? =
        withHandle(null) {
            BookCore.changeBookmarks(
                it, add, key.toByteArray(Charsets.UTF_8), place.toByteArray(Charsets.UTF_8), permille, seconds, file,
            )
        }?.let { String(it, Charsets.UTF_8) }

    /** Removes every bookmark of every book; false, and nothing changed, when that could not be saved. */
    fun clearBookmarks(file: BookmarkFile): Boolean = withHandle(false) { BookCore.clearBookmarks(it, file) }

    /** The core's refusal of a book of [size] bytes that was too large to copy. */
    fun openOversized(displayName: String, size: Long): ByteArray {
        val name = displayName.toByteArray(Charsets.UTF_8)
        return withHandle(BookCore.openFailed(name)) { BookCore.openOversized(it, name, size) }
    }

    /** What to answer for [url]; null only after [close]. */
    fun route(url: String, isGet: Boolean): Routed? =
        withHandle(null) { BookCore.route(it, url.toByteArray(Charsets.UTF_8), isGet) }

    fun setSetting(name: String, value: String): Boolean = withHandle(false) {
        BookCore.setSetting(it, name.toByteArray(Charsets.UTF_8), value.toByteArray(Charsets.UTF_8))
    }

    fun setReading(name: String, value: String): Boolean = withHandle(false) {
        BookCore.setReading(it, name.toByteArray(Charsets.UTF_8), value.toByteArray(Charsets.UTF_8))
    }

    /** Every setting by its saved name, in the desktop's order. */
    fun settings(): List<Pair<String, String>> = withHandle(ByteArray(0)) { BookCore.settingsText(it) }
        .let { String(it, Charsets.UTF_8) }
        .lineSequence().filter { '=' in it }
        .map { it.substringBefore('=') to it.substringAfter('=') }.toList()

    val themeName: String get() = text { BookCore.themeName(it) }
    val themeMessage: String get() = text { BookCore.themeMessage(it) }
    val readingMessage: String get() = text { BookCore.readingMessage(it) }

    fun hostMessage(version: String, systemLanguage: String): String =
        text { BookCore.hostMessage(it, version.toByteArray(Charsets.UTF_8), systemLanguage.toByteArray(Charsets.UTF_8)) }

    fun readerUrl(systemLanguage: String): String =
        text { BookCore.readerUrl(it, systemLanguage.toByteArray(Charsets.UTF_8)) }

    fun interfaceLanguage(systemLanguage: String): String =
        text { BookCore.interfaceLanguage(it, systemLanguage.toByteArray(Charsets.UTF_8)) }

    private inline fun text(call: (Long) -> ByteArray): String =
        String(withHandle(ByteArray(0), call), Charsets.UTF_8)

    override fun close() = lock.write {
        if (handle != 0L) {
            BookCore.destroy(handle)
            handle = 0L
        }
    }

    companion object {
        private val NOT_SERVED = ServedPart(404, ByteArray(0), ByteArray(0))

        fun openFailedMessage(displayName: String): ByteArray =
            BookCore.openFailed(displayName.toByteArray(Charsets.UTF_8))
    }
}
