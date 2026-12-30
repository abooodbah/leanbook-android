# The desktop's own tests of the core and the host rules, run on the copy of
# the core this app ships (app/src/main/cpp), with the host compiler; and
# book-dump, which writes what the core gives the reader for each generated
# book (BookDump.cpp).
#
#   cmake -S native-tests -B build/native-tests && cmake --build build/native-tests
#   ctest --test-dir build/native-tests --output-on-failure
#
# LEANBOOK_SOURCE names another folder that holds core/, miniz/ and
# pugixml/ the same way, for example a desktop checkout's files laid out by
# scripts/desktop-core-output.sh, so book-dump can be built from the desktop
# repository itself.
cmake_minimum_required(VERSION 3.22.1)
project(leanbook_native_tests C CXX)

set(LEANBOOK_SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/../app/src/main/cpp" CACHE PATH "Folder with core/, miniz/ and pugixml/")
set(DESKTOP_TESTS "${CMAKE_CURRENT_SOURCE_DIR}/desktop")

set(CORE_SOURCES Bookmarks ByteSource Css Entities Epub Find Library Links Paths Places Serve Sha1 Xml Zip)
list(TRANSFORM CORE_SOURCES PREPEND "${LEANBOOK_SOURCE}/core/")
list(TRANSFORM CORE_SOURCES APPEND ".cpp")

add_library(leanbook_core STATIC ${CORE_SOURCES}
  "${LEANBOOK_SOURCE}/miniz/miniz.c" "${LEANBOOK_SOURCE}/pugixml/pugixml.cpp")
target_compile_features(leanbook_core PUBLIC cxx_std_17)
target_include_directories(leanbook_core PUBLIC "${LEANBOOK_SOURCE}")
target_include_directories(leanbook_core SYSTEM PUBLIC "${LEANBOOK_SOURCE}/miniz" "${LEANBOOK_SOURCE}/pugixml")
# The same macros the desktop build and the app's build use.
target_compile_definitions(leanbook_core PUBLIC
  MINIZ_NO_STDIO MINIZ_NO_TIME MINIZ_NO_ARCHIVE_WRITING_APIS
  MINIZ_NO_ZLIB_COMPATIBLE_NAMES PUGIXML_NO_EXCEPTIONS PUGIXML_NO_XPATH)
set_source_files_properties(${CORE_SOURCES} PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-Wpedantic;-Werror")

option(LEANBOOK_ENABLE_FUZZ "Build the desktop's libFuzzer harness (Clang only)" OFF)
if(LEANBOOK_ENABLE_FUZZ)
  target_compile_options(leanbook_core PRIVATE -fsanitize=fuzzer-no-link,address,undefined)
  target_link_options(leanbook_core INTERFACE -fsanitize=address,undefined)
  add_executable(leanbook_fuzz_open "${DESKTOP_TESTS}/core/FuzzOpen.cpp" "${DESKTOP_TESTS}/core/TestZip.cpp")
  target_compile_options(leanbook_fuzz_open PRIVATE -fsanitize=fuzzer,address,undefined)
  target_link_options(leanbook_fuzz_open PRIVATE -fsanitize=fuzzer,address,undefined)
  target_link_libraries(leanbook_fuzz_open PRIVATE leanbook_core)
endif()

enable_testing()

foreach(test CoreTests BookmarkTests ServeTests FindTests)
  add_executable(${test} "${DESKTOP_TESTS}/core/${test}.cpp" "${DESKTOP_TESTS}/core/TestZip.cpp")
  target_link_libraries(${test} PRIVATE leanbook_core)
  add_test(NAME ${test} COMMAND ${test})
endforeach()
target_compile_definitions(FindTests PRIVATE LEANBOOK_FIND_CASES="${DESKTOP_TESTS}/fixtures/find-cases.txt")

add_executable(HostLogicTests "${DESKTOP_TESTS}/hosts/HostLogicTests.cpp")
target_include_directories(HostLogicTests PRIVATE "${DESKTOP_TESTS}")
target_link_libraries(HostLogicTests PRIVATE leanbook_core)
add_test(NAME HostLogicTests COMMAND HostLogicTests)

add_executable(leanbook-inspect "${DESKTOP_TESTS}/inspect/main.cpp")
target_link_libraries(leanbook-inspect PRIVATE leanbook_core)

find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
  add_test(NAME check_books
    COMMAND Python3::Interpreter "${DESKTOP_TESTS}/fixtures/check_books.py"
            $<TARGET_FILE:leanbook-inspect> "${CMAKE_CURRENT_BINARY_DIR}/books")
  # Find against a plain search of the chapters as they are served.
  add_test(NAME find_books COMMAND FindTests "${CMAKE_CURRENT_BINARY_DIR}/books")
  set_tests_properties(check_books PROPERTIES FIXTURES_SETUP books)
  set_tests_properties(find_books PROPERTIES FIXTURES_REQUIRED books)
endif()

add_executable(book-dump BookDump.cpp)
target_link_libraries(book-dump PRIVATE leanbook_core)
