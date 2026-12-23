add_executable(LampLightTest LampLightTest.cpp TotalFitTest.cpp)

target_include_directories(LampLightTest PRIVATE ../../src ../../lib)

target_link_libraries(LampLightTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(LampLightTest)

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
