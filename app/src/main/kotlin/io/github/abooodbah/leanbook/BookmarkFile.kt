package io.github.abooodbah.leanbook

import java.io.File
import java.io.FileNotFoundException
import java.io.FileOutputStream
import java.io.IOException

/**
 * bookmarks.txt in [folder], as the desktop keeps it (desktop 7). The core
 * writes its lines and calls [save] and [clear] from native code
 * (leanbook_jni.cpp) while a change waits for its answer. A bookmark is a
 * person's own mark, so nothing here loses one unseen: the file is replaced
 * whole, a damaged one is kept beside it first, and one that could not be
 * read is not written over.
 */
class BookmarkFile(private val folder: File) {
    private val file = File(folder, NAME)
    private val damagedCopy = File(folder, DAMAGED_NAME)

    @Volatile
    private var readable = true

    /** The file's text, or null when there is none or it cannot be read. */
    fun read(): ByteArray? = try {
        file.readBytes()
    } catch (error: FileNotFoundException) {
        // The same error stands for a file that is there but cannot be opened.
        readable = !file.exists()
        null
    } catch (error: IOException) {
        readable = false
        null
    }

    /** Replaces the file with [text]; [damaged] when the one there has lines the core could not use. */
    fun save(text: ByteArray, damaged: Boolean): Boolean {
        if (!readable) return false
        return try {
            if (damaged) file.copyTo(damagedCopy, overwrite = true)
            replace(text)
        } catch (error: IOException) {
            false
        }
    }

    /** Empties the file and removes the copy of a damaged one: every bookmark goes. */
    fun clear(): Boolean = try {
        val cleared = (!damagedCopy.exists() || damagedCopy.delete()) && replace(ByteArray(0))
        if (cleared) readable = true
        cleared
    } catch (error: IOException) {
        false
    }

    /** Written whole to a new file, and on the disk, before that takes the old one's place. */
    private fun replace(text: ByteArray): Boolean {
        val next = File(folder, "$NAME.new")
        FileOutputStream(next).use { output ->
            output.write(text)
            output.fd.sync()
        }
        return next.renameTo(file) || run { next.delete(); false }
    }

    private companion object {
        const val NAME = "bookmarks.txt"
        const val DAMAGED_NAME = "bookmarks-damaged.txt"
    }
}
