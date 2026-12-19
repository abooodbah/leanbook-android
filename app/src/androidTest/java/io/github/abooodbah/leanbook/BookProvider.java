package io.github.abooodbah.leanbook;

import android.content.ContentProvider;
import android.content.ContentValues;
import android.database.Cursor;
import android.database.MatrixCursor;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import android.provider.OpenableColumns;
import java.io.File;
import java.io.FileNotFoundException;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;

/**
 * Serves the generated test books (assets books/) as content URIs, as real
 * providers do. The path is a mode and a book name: "file/small.epub" gives
 * a descriptor of a file, which can seek; "pipe/small.epub" gives a pipe,
 * which cannot, as many mail and cloud apps do.
 *
 * <p>Written in Java on purpose: Android runs this provider in the test
 * package's own process, where the Kotlin standard library is missing because
 * the build leaves it out of the test APK (the app already has it).
 */
public final class BookProvider extends ContentProvider {
    public static final String AUTHORITY = "io.github.abooodbah.leanbook.books";

    public static Uri file(String name) {
        return Uri.parse("content://" + AUTHORITY + "/file/" + name);
    }

    public static Uri pipe(String name) {
        return Uri.parse("content://" + AUTHORITY + "/pipe/" + name);
    }

    @Override
    public boolean onCreate() {
        return true;
    }

    @Override
    public String getType(Uri uri) {
        return "application/epub+zip";
    }

    @Override
    public Cursor query(Uri uri, String[] projection, String selection, String[] selectionArgs, String sortOrder) {
        String name = uri.getLastPathSegment();
        String[] columns = projection != null
            ? projection
            : new String[] {OpenableColumns.DISPLAY_NAME, OpenableColumns.SIZE};
        Object[] row = new Object[columns.length];
        for (int i = 0; i < columns.length; i++) {
            if (OpenableColumns.DISPLAY_NAME.equals(columns[i])) {
                row[i] = name;
            } else if (OpenableColumns.SIZE.equals(columns[i])) {
                try {
                    row[i] = copy(name).length();
                } catch (IOException e) {
                    row[i] = null;
                }
            }
        }
        MatrixCursor cursor = new MatrixCursor(columns);
        cursor.addRow(row);
        return cursor;
    }

    @Override
    public ParcelFileDescriptor openFile(Uri uri, String mode) throws FileNotFoundException {
        if (!"r".equals(mode)) throw new SecurityException("read only");
        String path = uri.getPath() == null ? "" : uri.getPath();
        String name = uri.getLastPathSegment();
        try {
            File file = copy(name);
            if (path.startsWith("/file/")) {
                return ParcelFileDescriptor.open(file, ParcelFileDescriptor.MODE_READ_ONLY);
            }
            if (!path.startsWith("/pipe/")) throw new FileNotFoundException(path);
            ParcelFileDescriptor[] pipe = ParcelFileDescriptor.createReliablePipe();
            ParcelFileDescriptor write = pipe[1];
            new Thread(() -> {
                try (InputStream in = new java.io.FileInputStream(file);
                     OutputStream out = new ParcelFileDescriptor.AutoCloseOutputStream(write)) {
                    byte[] buffer = new byte[64 * 1024];
                    for (int read; (read = in.read(buffer)) >= 0; ) out.write(buffer, 0, read);
                } catch (IOException closed) {
                    // The reader stopped early.
                }
            }).start();
            return pipe[0];
        } catch (IOException e) {
            throw new FileNotFoundException(e.toString());
        }
    }

    /** The book copied once into this package's cache, so a descriptor can seek. */
    private synchronized File copy(String name) throws IOException {
        if (name == null || name.contains("/") || name.startsWith(".")) throw new FileNotFoundException(name);
        File folder = new File(getContext().getCacheDir(), "provided");
        folder.mkdirs();
        File file = new File(folder, name);
        if (file.isFile()) return file;
        File partial = new File(folder, name + ".part");
        try (InputStream in = getContext().getAssets().open("books/" + name);
             OutputStream out = new FileOutputStream(partial)) {
            byte[] buffer = new byte[64 * 1024];
            for (int read; (read = in.read(buffer)) >= 0; ) out.write(buffer, 0, read);
        }
        if (!partial.renameTo(file)) throw new IOException("could not keep " + file);
        return file;
    }

    @Override
    public Uri insert(Uri uri, ContentValues values) {
        return null;
    }

    @Override
    public int delete(Uri uri, String selection, String[] selectionArgs) {
        return 0;
    }

    @Override
    public int update(Uri uri, ContentValues values, String selection, String[] selectionArgs) {
        return 0;
    }
}
