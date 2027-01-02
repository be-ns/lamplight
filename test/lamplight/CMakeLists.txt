add_executable(LampLightTest FinishTest.cpp TitleStackTest.cpp FolioTest.cpp FontFileTest.cpp LampLightTest.cpp MarginaliaTest.cpp NightSkyTest.cpp ReaderSheetTest.cpp SavesTest.cpp ShelfTest.cpp TitleLinesTest.cpp TotalFitTest.cpp)

target_compile_definitions(LampLightTest PRIVATE FONT_DIR="${REPO_ROOT}/lib/EpdFont/builtinFonts/source" LAMPLIGHT=1)
target_include_directories(LampLightTest PRIVATE ../../src ../../lib ../../lib/Epub)

target_link_libraries(LampLightTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(LampLightTest)

# Same declaration as test/chunked_reply: ArduinoJson 7.4.2 as pinned in platformio.ini, headers only.
FetchContent_Declare(arduinojson GIT_REPOSITORY https://github.com/bblanchon/ArduinoJson.git GIT_TAG v7.4.2
                     SOURCE_SUBDIR no-build)
FetchContent_MakeAvailable(arduinojson)

add_executable(LampShelfTest
  LampShelfTest.cpp
  ${REPO_ROOT}/src/lamplight/Catalog.cpp
  ${REPO_ROOT}/src/lamplight/FolderList.cpp
  ${REPO_ROOT}/src/lamplight/JsonFile.cpp
  ${REPO_ROOT}/src/lamplight/LampShelf.cpp
  ${REPO_ROOT}/src/lamplight/PieceList.cpp
  ${REPO_ROOT}/lib/FsHelpers/FsHelpers.cpp
  ${REPO_ROOT}/lib/Utf8/Utf8.cpp
)
target_compile_definitions(LampShelfTest PRIVATE LAMPLIGHT=1)
target_include_directories(LampShelfTest PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/stubs
  ${REPO_ROOT}/test/library_builder/stubs
  ${REPO_ROOT}/test/fs_helpers/stubs
  ${REPO_ROOT}/src
  ${REPO_ROOT}/src/lamplight
  ${REPO_ROOT}/lib/FsHelpers
  ${REPO_ROOT}/lib/LibraryIndex
  ${REPO_ROOT}/lib/Memory
  ${REPO_ROOT}/lib/Serialization
  ${REPO_ROOT}/lib/Utf8
)
target_include_directories(LampShelfTest SYSTEM PRIVATE ${arduinojson_SOURCE_DIR}/src)
target_link_libraries(LampShelfTest PRIVATE crosspoint_test_common GTest::gtest_main)

gtest_discover_tests(LampShelfTest)

add_executable(BookPositionTest
  BookPositionTest.cpp
  ${REPO_ROOT}/src/util/BookProgress.cpp
  ${REPO_ROOT}/lib/Epub/Epub/BookMetadataCache.cpp
  ${REPO_ROOT}/lib/FsHelpers/FsHelpers.cpp
  ${REPO_ROOT}/lib/Utf8/Utf8.cpp
)
target_include_directories(BookPositionTest PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/position_stubs
  ${REPO_ROOT}/lib/FsHelpers
  ${REPO_ROOT}/test/fs_helpers/stubs
  ${REPO_ROOT}/test/book_metadata_cache/stubs
  ${REPO_ROOT}/lib/Epub
  ${REPO_ROOT}/lib/Memory
  ${REPO_ROOT}/lib/Serialization
  ${REPO_ROOT}/lib/Utf8
  ${REPO_ROOT}/test/chapter_html_slim_parser/stubs
  ${REPO_ROOT}/src
)
target_link_libraries(BookPositionTest PRIVATE crosspoint_test_common GTest::gtest_main)

gtest_discover_tests(BookPositionTest)

add_executable(EvenLinesTest
  EvenLinesTest.cpp
  ${REPO_ROOT}/lib/Epub/Epub/ParsedText.cpp
  ${REPO_ROOT}/lib/Epub/Epub/WordStore.cpp
  ${REPO_ROOT}/lib/Epub/Epub/blocks/TextBlock.cpp
  ${REPO_ROOT}/lib/Epub/Epub/CjkBreaks.cpp
  ${REPO_ROOT}/lib/Epub/Epub/hyphenation/Hyphenator.cpp
  ${REPO_ROOT}/lib/Epub/Epub/hyphenation/LanguageRegistry.cpp
  ${REPO_ROOT}/lib/Epub/Epub/hyphenation/LiangHyphenation.cpp
  ${REPO_ROOT}/lib/Epub/Epub/hyphenation/HyphenationCommon.cpp
  ${REPO_ROOT}/lib/MiniBidi/BidiUtils.cpp
  ${REPO_ROOT}/lib/MiniBidi/minibidi.c
  ${REPO_ROOT}/lib/Utf8/Utf8.cpp
)

target_compile_definitions(EvenLinesTest PRIVATE LAMPLIGHT=1)

target_include_directories(EvenLinesTest PRIVATE
  ${REPO_ROOT}/test/chapter_html_slim_parser/stubs
  ${REPO_ROOT}/lib
  ${REPO_ROOT}/lib/Epub
  ${REPO_ROOT}/lib/Epub/Epub
  ${REPO_ROOT}/lib/EpdFont
  ${REPO_ROOT}/lib/Utf8
  ${REPO_ROOT}/lib/Memory
  ${REPO_ROOT}/lib/Serialization
  ${REPO_ROOT}/lib/MiniBidi
  ${REPO_ROOT}/lib/FsHelpers
)

target_link_libraries(EvenLinesTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(EvenLinesTest)

get_target_property(PARSER_SOURCES ChapterHtmlSlimParserTest SOURCES)
list(FILTER PARSER_SOURCES INCLUDE REGEX "^${REPO_ROOT}/lib/")
get_target_property(PARSER_INCLUDES ChapterHtmlSlimParserTest INCLUDE_DIRECTORIES)
set(NOTE_SOURCES
  ${REPO_ROOT}/lib/Epub/Epub/LampNotes.cpp
  ${REPO_ROOT}/lib/Epub/Epub/parsers/LampPageNotes.cpp
)

foreach(name LineGridTest PageNotesTest)
  add_executable(${name}
    ${name}.cpp
    ${REPO_ROOT}/test/chapter_html_slim_parser/ParserLinkStubs.cpp
    ${PARSER_SOURCES}
    ${NOTE_SOURCES}
  )
  target_compile_definitions(${name} PRIVATE LAMPLIGHT=1)
  target_include_directories(${name} PRIVATE ${PARSER_INCLUDES} ${CMAKE_CURRENT_SOURCE_DIR}/stubs)
  target_link_libraries(${name} PRIVATE crosspoint_test_common GTest::gtest_main expat)
  gtest_discover_tests(${name})
endforeach()

add_executable(InvisibleGlyphTest
  InvisibleGlyphTest.cpp
  ${REPO_ROOT}/lib/EpdFont/EpdFont.cpp
  ${REPO_ROOT}/lib/EpdFont/EpdFontFamily.cpp
  ${REPO_ROOT}/lib/EpdFont/LampStandIn.cpp
  ${REPO_ROOT}/lib/Utf8/Utf8.cpp
)
target_compile_definitions(InvisibleGlyphTest PRIVATE LAMPLIGHT=1)
target_include_directories(InvisibleGlyphTest PRIVATE
  ${REPO_ROOT}/lib/EpdFont
  ${REPO_ROOT}/lib/Epub
  ${REPO_ROOT}/lib/Utf8
)
target_link_libraries(InvisibleGlyphTest PRIVATE crosspoint_test_common GTest::gtest_main)

gtest_discover_tests(InvisibleGlyphTest)

# What is drawn for a character that the font lacks.
add_executable(StandInTest
  StandInTest.cpp
  ${REPO_ROOT}/lib/EpdFont/EpdFont.cpp
  ${REPO_ROOT}/lib/EpdFont/EpdFontFamily.cpp
  ${REPO_ROOT}/lib/EpdFont/LampStandIn.cpp
  ${REPO_ROOT}/lib/Utf8/Utf8.cpp
)
target_compile_definitions(StandInTest PRIVATE LAMPLIGHT=1)
target_include_directories(StandInTest PRIVATE
  ${REPO_ROOT}/lib/EpdFont
  ${REPO_ROOT}/lib/Epub
  ${REPO_ROOT}/lib/Utf8
)
target_link_libraries(StandInTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(StandInTest)

# One of CrossPoint's own suites again, in a Lamplight build.
function(crosspoint_suite name target dir)
  get_target_property(sources ${target} SOURCES)
  list(TRANSFORM sources PREPEND "${REPO_ROOT}/test/${dir}/" REGEX "^[^/]")
  get_target_property(includes ${target} INCLUDE_DIRECTORIES)
  get_target_property(libraries ${target} LINK_LIBRARIES)
  add_executable(${name} ${sources} ${ARGN})
  target_compile_definitions(${name} PRIVATE LAMPLIGHT=1)
  target_include_directories(${name} PRIVATE ${includes} ${REPO_ROOT}/lib ${CMAKE_CURRENT_SOURCE_DIR}/stubs)
  target_link_libraries(${name} PRIVATE ${libraries})
  gtest_discover_tests(${name} TEST_PREFIX "${name}.")
endfunction()

# Korean keeps CrossPoint's line breaker.
crosspoint_suite(KoreanLamplightTest KoreanLineBreakingTest korean_line_breaking)
# In safe mode every page is CrossPoint's.
crosspoint_suite(SafeModePagesTest ChapterHtmlSlimParserTest chapter_html_slim_parser SafeMode.cpp ${NOTE_SOURCES})
crosspoint_suite(SafeModeDashesTest EmDashLineBreakingTest em_dash_line_breaking SafeMode.cpp)

set(FONT_ENGINE ${REPO_ROOT}/freeink-sdk/libs/font/FreeInkFont)
file(GLOB FREETYPE_SOURCES ${FONT_ENGINE}/src/freetype/*.c)

add_executable(LetterFitTest
  LetterFitTest.cpp
  ${REPO_ROOT}/lib/EpdFont/LetterFit.cpp
  ${FONT_ENGINE}/src/FtFont.cpp
  ${FONT_ENGINE}/src/FontAlloc.c
  ${FONT_ENGINE}/src/Gsub.cpp
  ${FONT_ENGINE}/src/Gpos.cpp
  ${FREETYPE_SOURCES}
)

target_compile_definitions(LetterFitTest PRIVATE
  LAMPLIGHT=1
  BOARD_HAS_PSRAM=1
  FREEINK_FONT_ENABLE_AUTOHINT=1
  FREEINK_FONT_ENABLE_CFF=1
  FONT_DIR="${REPO_ROOT}/lib/EpdFont/builtinFonts/source"
)

target_include_directories(LetterFitTest PRIVATE
  ${REPO_ROOT}/lib
  ${FONT_ENGINE}/include
  ${FONT_ENGINE}/third_party/freetype/include
  ${FONT_ENGINE}/third_party/stb
)

target_link_libraries(LetterFitTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(LetterFitTest)
