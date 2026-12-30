cmake_minimum_required(VERSION 3.22.1)
project(leanbook C CXX)

# core/, miniz and pugixml are copied unchanged from the desktop repository
# by scripts/update-core.sh; third_party/desktop-files.sha256 names the
# commit. These are the desktop's core sources (its src/core/CMakeLists.txt).
add_library(leanbook SHARED
    leanbook_jni.cpp
    core/Bookmarks.cpp core/ByteSource.cpp core/Css.cpp core/Entities.cpp core/Epub.cpp core/Find.cpp
    core/Library.cpp core/Links.cpp core/Paths.cpp core/Places.cpp core/Serve.cpp
    core/Sha1.cpp core/Xml.cpp core/Zip.cpp
    miniz/miniz.c
    pugixml/pugixml.cpp)

target_include_directories(leanbook PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_include_directories(leanbook SYSTEM PRIVATE miniz pugixml)
# The same macros the desktop build uses for these two libraries.
target_compile_definitions(leanbook PRIVATE
    MINIZ_NO_STDIO MINIZ_NO_TIME MINIZ_NO_ARCHIVE_WRITING_APIS
    MINIZ_NO_ZLIB_COMPATIBLE_NAMES PUGIXML_NO_EXCEPTIONS PUGIXML_NO_XPATH)
target_compile_features(leanbook PRIVATE cxx_std_17)
target_compile_options(leanbook PRIVATE
    -O2 -fvisibility=hidden -ffunction-sections -fdata-sections)
# Unused core functions (file and path helpers for the desktop hosts) are
# dropped by --gc-sections. 16 KB pages are required by Google Play for apps
# that target Android 15 or later. Only the JNI entry points are exported
# (exports.map), so the linker can drop what nothing calls, including the
# statically linked C++ runtime's unused code.
target_link_options(leanbook PRIVATE -Wl,--gc-sections -Wl,-z,max-page-size=16384
    -Wl,--exclude-libs,ALL
    -Wl,--version-script=${CMAKE_CURRENT_SOURCE_DIR}/exports.map)
set_property(TARGET leanbook APPEND PROPERTY LINK_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/exports.map)
