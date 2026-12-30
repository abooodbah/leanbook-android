# The app has no reflection or serialization. Native and JavaScript entry
# points get their keep rules next to the code that needs them.

# Created from native code (leanbook_jni.cpp).
-keep class io.github.abooodbah.leanbook.ServedPart {
    <init>(int, byte[], byte[]);
}
-keep class io.github.abooodbah.leanbook.Routed {
    <init>(int, int, byte[], byte[], byte[]);
}

# Called from native code (leanbook_jni.cpp).
-keep class io.github.abooodbah.leanbook.BookmarkFile {
    boolean save(byte[], boolean);
    boolean clear();
}
