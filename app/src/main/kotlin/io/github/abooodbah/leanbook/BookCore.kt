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
}

/**
 * A part as the core serves it. [status] is 200 or 404; [contentType] is the
 * core's, with a charset for text, as UTF-8.
 */
class ServedPart(val status: Int, val contentType: ByteArray, val body: ByteArray)

/**
 * The desktop's Library and PlaceStore (core/Library.h, core/Places.h): the
 * books open in the app and the remembered places. Thread safe: WebView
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
