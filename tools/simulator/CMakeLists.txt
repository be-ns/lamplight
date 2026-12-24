# lampsim: the Lamplight firmware as a Linux program. See README.md.
cmake_minimum_required(VERSION 3.22)
project(lampsim C CXX)

get_filename_component(REPOSITORY "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(LAMPSIM_FIRMWARE "${REPOSITORY}" CACHE PATH "Firmware tree to build; its git-ignored web page headers are written there")
get_filename_component(FIRMWARE "${LAMPSIM_FIRMWARE}" ABSOLUTE)
if(NOT EXISTS "${FIRMWARE}/src/main.cpp" OR NOT EXISTS "${FIRMWARE}/freeink-sdk/libs")
  message(FATAL_ERROR "No firmware with its freeink-sdk submodule in ${FIRMWARE}.")
endif()
set(LAMPSIM_LIBDEPS "${FIRMWARE}/.pio/libdeps/x4pro" CACHE PATH "Libraries PlatformIO downloaded for env:x4pro")
set(LAMPSIM_VERSION "simulator" CACHE STRING "Version the firmware shows; fixed, so screenshots do not change per commit")
option(LAMPSIM_32BIT "Build with -m32, so size_t, long and hashes match the ESP32" ON)
option(LAMPSIM_SANITIZE "Build with address and undefined-behaviour sanitizers" OFF)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()
set(CMAKE_CXX_FLAGS_RELWITHDEBINFO "-O1 -g1")
set(CMAKE_C_FLAGS_RELWITHDEBINFO "-O1 -g1")
# The device compiles C as C17. Newer GCC would take C23, where a library may not define its own bool.
set(CMAKE_C_STANDARD 17)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_EXTENSIONS ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
find_package(Python3 REQUIRED COMPONENTS Interpreter)

if(NOT EXISTS "${LAMPSIM_LIBDEPS}/SdFat/src/SdFat.h")
  message(FATAL_ERROR "No libraries in ${LAMPSIM_LIBDEPS}. Build env:x4pro once with PlatformIO, or pass "
                      "-DLAMPSIM_LIBDEPS=<path>/.pio/libdeps/x4pro.")
endif()

# --- Generated headers, by the same scripts the device build runs ----------------

set(GENERATED "${CMAKE_BINARY_DIR}/generated")
file(MAKE_DIRECTORY "${GENERATED}/i18n" "${GENERATED}/fonts")
# All of lib/I18n is built from a copy. The device build leaves its own I18nKeys.h
# in lib/I18n, where the quoted include in I18n.h would find it before ours.
file(GLOB I18N_SOURCES CONFIGURE_DEPENDS "${FIRMWARE}/lib/I18n/translations/*")
file(GLOB_RECURSE WEB_SOURCES CONFIGURE_DEPENDS "${FIRMWARE}/src/*.html" "${FIRMWARE}/src/*.js" "${FIRMWARE}/src/*.css"
     "${FIRMWARE}/src/*.svg")
file(GLOB FONT_SOURCES CONFIGURE_DEPENDS "${FIRMWARE}/lib/EpdFont/builtinFonts/*.h")
add_custom_command(
  OUTPUT "${GENERATED}/i18n/I18nKeys.h" "${GENERATED}/i18n/I18nStrings.h" "${GENERATED}/i18n/I18nStrings.cpp"
         "${GENERATED}/i18n/I18n.h" "${GENERATED}/i18n/I18n.cpp"
  COMMAND "${Python3_EXECUTABLE}" scripts/gen_i18n.py lib/I18n/translations "${GENERATED}/i18n"
  COMMAND "${CMAKE_COMMAND}" -E copy lib/I18n/I18n.h lib/I18n/I18n.cpp "${GENERATED}/i18n"
  DEPENDS ${I18N_SOURCES} "${FIRMWARE}/scripts/gen_i18n.py" "${FIRMWARE}/lib/I18n/I18n.h" "${FIRMWARE}/lib/I18n/I18n.cpp"
  WORKING_DIRECTORY "${FIRMWARE}"
  VERBATIM)
# build_html.py writes its git-ignored headers next to the pages.
add_custom_command(
  OUTPUT "${GENERATED}/web.stamp"
  COMMAND "${Python3_EXECUTABLE}" scripts/build_html.py > "${GENERATED}/web.log"
  COMMAND "${CMAKE_COMMAND}" -E touch "${GENERATED}/web.stamp"
  DEPENDS ${WEB_SOURCES} "${FIRMWARE}/scripts/build_html.py"
  WORKING_DIRECTORY "${FIRMWARE}"
  VERBATIM)
add_custom_command(
  OUTPUT "${GENERATED}/fonts/BuiltinFontsShared.generated.h"
  COMMAND "${Python3_EXECUTABLE}" lib/EpdFont/scripts/share_builtin_tables.py lib/EpdFont/builtinFonts
          "${GENERATED}/fonts"
  DEPENDS ${FONT_SOURCES} "${FIRMWARE}/lib/EpdFont/scripts/share_builtin_tables.py"
  WORKING_DIRECTORY "${FIRMWARE}"
  VERBATIM)
add_custom_target(generated_headers DEPENDS "${GENERATED}/i18n/I18nKeys.h" "${GENERATED}/web.stamp"
                                            "${GENERATED}/fonts/BuiltinFontsShared.generated.h")

# --- Flags -----------------------------------------------------------------------

add_library(flags INTERFACE)
# From [base] and [env:x4pro] in platformio.ini.
target_compile_definitions(
  flags
  INTERFACE LAMPLIGHT=1
            FREEINK_DEVICE_X4PRO=1
            FREEINK_CAP_USB_MSC=1
            FREEINK_CAP_BLE_HID_HOST=1
            FREEINK_BLE_STACK_IN_PSRAM=1
            BOARD_HAS_PSRAM
            USB_PRODUCT="CrossPoint_X4_Pro"
            USB_MANUFACTURER="CrossPoint"
            ENABLE_SERIAL_LOG
            CROSSPOINT_WAIT_FOR_USB_SERIAL
            CROSSPOINT_SERIAL_TEST_HOOKS
            LOG_LEVEL=2
            USE_BLOCK_DEVICE_INTERFACE=1
            ARDUINO_USB_MODE=1
            ARDUINO_USB_CDC_ON_BOOT=1
            EINK_DISPLAY_SINGLE_BUFFER_MODE=1
            DISABLE_FS_H_WARNING=1
            DESTRUCTOR_CLOSES_FILE=1
            XML_GE=0
            XML_CONTEXT_BYTES=0
            FREEINK_UI_COMPONENT_STYLE=0
            WEBSOCKETS_SERVER_CLIENT_MAX=2
            USE_UTF8_LONG_NAMES=1
            MAX_WIDTH=3072
            USE_SEPARATE_FAT_CACHE=1
            USE_SPI_ARRAY_TRANSFER=1
            PNG_MAX_BUFFERED_PIXELS=16416
            FREEINK_FONT_ENABLE_AUTOHINT=1
            FREEINK_FONT_ENABLE_CFF=1
            CONTENT_EXTERNAL_MINIZ=1
            FREEINK_CONTENT_WOLFSSL=1
            CROSSPOINT_PACKED_BUILTIN_FONTS
            CROSSPOINT_ACCELERATED_IMAGES=1
            CROSSPOINT_VERSION="${LAMPSIM_VERSION}"
            # What the toolchain would add.
            ARDUINO=10812
            ARDUINO_ARCH_ESP32
            ESP32
            ESP_PLATFORM
            _TIME_BITS=64
            _FILE_OFFSET_BITS=64)
target_compile_options(flags INTERFACE -Wno-bidi-chars -fno-strict-aliasing -funsigned-char -ffunction-sections
                                       -fdata-sections
                                       $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>)
if(LAMPSIM_32BIT)
  target_compile_options(flags INTERFACE -m32 -msse2 -mfpmath=sse)
  target_link_options(flags INTERFACE -m32)
endif()
target_link_options(flags INTERFACE -no-pie -Wl,--gc-sections -Wl,--wrap=pthread_mutex_lock -Wl,--wrap=pthread_mutex_trylock
                                    -Wl,--wrap=pthread_mutex_unlock)
target_compile_options(flags INTERFACE -fno-pie)
if(LAMPSIM_SANITIZE)
  # The ESP32-S3 loads unaligned words in hardware.
  target_compile_options(flags INTERFACE -fsanitize=address,undefined -fno-sanitize=alignment -fno-omit-frame-pointer)
  target_link_options(flags INTERFACE -fsanitize=address,undefined)
endif()

# --- Include paths, the way PlatformIO's library finder lays them out ------------

set(SDK "${FIRMWARE}/freeink-sdk/libs")
set(SDK_LIBS
    hardware/BatteryMonitor
    hardware/InputManager
    hardware/HapticManager
    hardware/SDCardManager
    hardware/BoardConfig
    hardware/XteinkDetect
    hardware/PowerManager
    hardware/MemoryManager
    hardware/FrontlightManager
    hardware/Rtc
    hardware/Imu
    hardware/UsbMassStorage
    display/FreeInkDisplay
    ui/FreeInkUI
    assets/Icons
    font/FreeInkFont
    network/SecureNet
    network/JsonSax
    network/Opds
    network/CatalogList
    network/BleKeyboardHost
    book/ContentProtection)
set(INCLUDES "${CMAKE_CURRENT_SOURCE_DIR}/shims" "${GENERATED}/i18n" "${GENERATED}/fonts" "${FIRMWARE}/src"
             "${FIRMWARE}/lib/expat" "${SDK}/font/FreeInkFont/third_party/stb"
             "${SDK}/font/FreeInkFont/third_party/freetype/include" "${SDK}/hardware/SDCardManager/src")
file(GLOB LIB_DIRS LIST_DIRECTORIES true "${FIRMWARE}/lib/*")
list(REMOVE_ITEM LIB_DIRS "${FIRMWARE}/lib/I18n")
foreach(lib ${SDK_LIBS})
  list(APPEND LIB_DIRS "${SDK}/${lib}")
endforeach()
foreach(dep SdFat PNGdec JPEGDEC AnimatedGIF QRCode ArduinoJson)
  list(APPEND LIB_DIRS "${LAMPSIM_LIBDEPS}/${dep}")
endforeach()
foreach(dir ${LIB_DIRS})
  if(IS_DIRECTORY "${dir}/include")
    list(APPEND INCLUDES "${dir}/include")
  endif()
  if(IS_DIRECTORY "${dir}/src")
    list(APPEND INCLUDES "${dir}/src")
  elseif(IS_DIRECTORY "${dir}")
    list(APPEND INCLUDES "${dir}")
  endif()
endforeach()
target_include_directories(flags INTERFACE ${INCLUDES})

# --- Sources ---------------------------------------------------------------------

file(GLOB_RECURSE FIRMWARE_SOURCES CONFIGURE_DEPENDS "${FIRMWARE}/src/*.cpp" "${FIRMWARE}/lib/*.cpp"
     "${FIRMWARE}/lib/*.c")
list(FILTER FIRMWARE_SOURCES EXCLUDE REGEX
     "/(test|tests|third_party|scripts)/|/src/platform/|/lib/expat/|/lib/I18n/")
list(APPEND FIRMWARE_SOURCES "${GENERATED}/i18n/I18n.cpp" "${GENERATED}/i18n/I18nStrings.cpp")

set(LIBRARY_SOURCES "${FIRMWARE}/lib/expat/xmlparse.c" "${FIRMWARE}/lib/expat/xmlrole.c"
                    "${FIRMWARE}/lib/expat/xmltok.c")
foreach(lib ${SDK_LIBS})
  file(GLOB_RECURSE found CONFIGURE_DEPENDS "${SDK}/${lib}/src/*.cpp" "${SDK}/${lib}/src/*.c")
  list(APPEND LIBRARY_SOURCES ${found})
endforeach()
# Replaced by src/card.cpp, src/usb.cpp, src/ble.cpp and src/crypto.cpp.
list(FILTER LIBRARY_SOURCES EXCLUDE REGEX
     "SdmmcBlockDevice.cpp$|UsbMassStorage.cpp$|/BleKeyboardHost/|WolfsslCrypto.cpp$|/ContentProtection/src/vendor/")
foreach(dep SdFat PNGdec JPEGDEC AnimatedGIF QRCode)
  file(GLOB_RECURSE found "${LAMPSIM_LIBDEPS}/${dep}/src/*.cpp" "${LAMPSIM_LIBDEPS}/${dep}/src/*.c")
  list(APPEND LIBRARY_SOURCES ${found})
endforeach()

file(GLOB SIM_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp")

add_library(libraries STATIC ${LIBRARY_SOURCES})
target_link_libraries(libraries PUBLIC flags)
target_compile_options(libraries PRIVATE -w)
add_dependencies(libraries generated_headers)

add_executable(lampsim ${SIM_SOURCES} ${FIRMWARE_SOURCES})
target_link_libraries(lampsim PRIVATE libraries)
add_dependencies(lampsim generated_headers)
set_source_files_properties(${SIM_SOURCES} PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra")
# src/text.cpp listens in on these calls, and looks at the renderer's private state.
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/src/text.cpp" PROPERTIES COMPILE_OPTIONS
                                                                                  "-Wall;-Wextra;-fno-access-control")
foreach(symbol 11clearScreenEh
               8drawTextEiiiPKcbN13EpdFontFamily5StyleEN9BidiUtils11BidiBaseDirEa
               8drawTextEiiiRKNS_11LaidOutTextEbN13EpdFontFamily5StyleEN9BidiUtils11BidiBaseDirEa
               16drawCenteredTextEiiPKcbN13EpdFontFamily5StyleEN9BidiUtils11BidiBaseDirE
               19drawScaledCodepointEijN13EpdFontFamily5StyleEiii)
  target_link_options(lampsim PRIVATE "-Wl,--wrap=_ZNK11GfxRenderer${symbol}")
endforeach()

# Plain C in place of the vector assembly.
file(GLOB IMAGE_OPS "${FIRMWARE}/lib/ImageOps/src/*.cpp")
set_source_files_properties(${IMAGE_OPS} PROPERTIES COMPILE_DEFINITIONS LAMPSIM_SCALAR)
