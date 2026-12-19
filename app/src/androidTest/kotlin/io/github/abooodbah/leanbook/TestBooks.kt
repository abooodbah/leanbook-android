package io.github.abooodbah.leanbook

import android.os.ParcelFileDescriptor
import androidx.test.platform.app.InstrumentationRegistry
import java.io.File

/**
 * The books the desktop's make_books.py writes at build time (the
 * makeTestBooks task), in the test APK's assets under books/, and the files
 * the core comparison reads under core/.
 */
object TestBooks {
    private val instrumentation get() = InstrumentationRegistry.getInstrumentation()

    /** The test APK's assets. */
    private val assets get() = instrumentation.context.assets

    val names: List<String> by lazy {
        // The names are ASCII, so this is the byte order book-dump uses.
        assets.list("books").orEmpty().filter { it.endsWith(".epub") }.sorted()
    }

    fun bytes(name: String): ByteArray = assets.open("books/$name").use { it.readBytes() }

    fun coreFile(name: String): ByteArray = assets.open("core/$name").use { it.readBytes() }

    /** A copy of [name] in the app's cache, which a file descriptor can seek. */
    fun file(name: String): File {
        val folder = File(instrumentation.targetContext.cacheDir, "test-books").apply { mkdirs() }
        val file = File(folder, name)
        if (!file.isFile) {
            val partial = File(folder, "$name.part")
            assets.open("books/$name").use { input -> partial.outputStream().use { input.copyTo(it) } }
            check(partial.renameTo(file))
        }
        return file
    }

    /** Opens [file] in [library] as the app does: through a read-only descriptor. */
    fun open(library: BookLibrary, file: File, displayName: String = file.name): String =
        ParcelFileDescriptor.open(file, ParcelFileDescriptor.MODE_READ_ONLY).use { descriptor ->
            String(library.open(descriptor.fd, displayName), Charsets.UTF_8)
        }
}
