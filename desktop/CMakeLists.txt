#
# SPDX-FileCopyrightText: 2026 Josh Murray
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
# CardSpot for Linux and macOS: a Qt 6 desktop front end on the same hotspot engine as the Cardputer app.
#
#   cmake -S desktop -B build/desktop -DCMAKE_BUILD_TYPE=Release
#   cmake --build build/desktop -j
#   ./build/desktop/cardspot-desktop
#
# The Cardputer build (the CMakeLists.txt one level up) is separate and unaffected.

cmake_minimum_required(VERSION 3.21)

project(cardspot-desktop VERSION 0.2.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

set(CARDSPOT_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/..")
cmake_path(NORMAL_PATH CARDSPOT_ROOT)

# The bridge over Bluetooth LE: on for macOS. Off on Linux, where BlueZ proved too unreliable with the bridge
# (turn it on with -DCARDSPOT_BLUETOOTH=ON to work on it).
if(APPLE)
    set(bluetooth_default ON)
else()
    set(bluetooth_default OFF)
endif()
option(CARDSPOT_BLUETOOTH "Reach the hotspot's bridge over Bluetooth LE" ${bluetooth_default})

find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets)
if(CARDSPOT_BLUETOOTH)
    find_package(Qt6 6.4 REQUIRED COMPONENTS Bluetooth)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        find_package(Qt6 6.4 REQUIRED COMPONENTS DBus)   # pairing the Bluetooth bridge through BlueZ
    endif()
endif()
find_package(Threads REQUIRED)

# nlohmann/json (header only): the system's if there is one, otherwise fetched.
find_package(nlohmann_json 3.10 QUIET)
if(NOT nlohmann_json_FOUND)
    include(FetchContent)
    set(JSON_BuildTests OFF CACHE INTERNAL "")
    set(JSON_Install OFF CACHE INTERNAL "")
    FetchContent_Declare(nlohmann_json
        GIT_REPOSITORY https://github.com/nlohmann/json.git
        GIT_TAG        v3.11.3
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(nlohmann_json)
endif()

# ----------------------------------------------------------------------------------------------------------------
# The G4KLX programs, built exactly as for the Cardputer (see ../CMakeLists.txt).
# ----------------------------------------------------------------------------------------------------------------
set(MMDVMHOST_DIR "${CARDSPOT_ROOT}/third_party/MMDVMHost")
file(GLOB MMDVMHOST_SOURCES CONFIGURE_DEPENDS "${MMDVMHOST_DIR}/*.cpp")
list(FILTER MMDVMHOST_SOURCES EXCLUDE REGEX "/(DStar|YSF|NXDN|FM|AX25)[^/]*\\.cpp$")
add_library(mmdvmhost STATIC ${MMDVMHOST_SOURCES})
target_include_directories(mmdvmhost
    PUBLIC "${MMDVMHOST_DIR}"
    PRIVATE "${CARDSPOT_ROOT}/third_party/compat")
target_compile_definitions(mmdvmhost PUBLIC MMDVM_EMBEDDED USE_DMR_DIRECT)
target_compile_options(mmdvmhost PRIVATE -w)
target_link_libraries(mmdvmhost PUBLIC nlohmann_json::nlohmann_json Threads::Threads)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_link_libraries(mmdvmhost PUBLIC util)
endif()

foreach(gateway P25Gateway DAPNETGateway)
    string(TOLOWER ${gateway} target)
    set(dir "${CARDSPOT_ROOT}/third_party/${gateway}")
    file(GLOB sources CONFIGURE_DEPENDS "${dir}/*.cpp")
    add_library(${target} STATIC ${sources})
    target_include_directories(${target} PRIVATE "${dir}")
    target_compile_definitions(${target} PRIVATE CARDSPOT_EMBEDDED)
    file(GLOB rename_header "${dir}/cardspot_*_rename.h")
    target_compile_options(${target} PRIVATE -include "${rename_header}" -w)
    target_link_libraries(${target} PUBLIC nlohmann_json::nlohmann_json Threads::Threads)
endforeach()

# ----------------------------------------------------------------------------------------------------------------
# The hotspot engine and the models shared with the Cardputer app (no LVGL in any of them).
# ----------------------------------------------------------------------------------------------------------------
add_library(cardspot_engine STATIC
    "${CARDSPOT_ROOT}/src/platform/hotspot/hotspot_engine.cpp"
    "${CARDSPOT_ROOT}/src/platform/hotspot/hotspot_settings.cpp"
    "${CARDSPOT_ROOT}/src/platform/hotspot/bridge_console.cpp"
    "${CARDSPOT_ROOT}/src/platform/hotspot/dmr_ids.cpp"
    "${CARDSPOT_ROOT}/src/platform/hotspot/dvref_hosts.cpp"
    "${CARDSPOT_ROOT}/src/platform/hotspot/curl_fetch.cpp"
    "${CARDSPOT_ROOT}/src/model/callsign_country.cpp"
    "${CARDSPOT_ROOT}/src/model/p25_talkgroups.cpp"
    "${CARDSPOT_ROOT}/src/model/settings_form.cpp")
target_include_directories(cardspot_engine PUBLIC
    "${CARDSPOT_ROOT}/src/platform"
    "${CARDSPOT_ROOT}/src/model")
target_compile_definitions(cardspot_engine PUBLIC CARDSPOT_VERSION="${PROJECT_VERSION}")
target_link_libraries(cardspot_engine PUBLIC mmdvmhost p25gateway dapnetgateway nlohmann_json::nlohmann_json)

# ----------------------------------------------------------------------------------------------------------------
# The desktop app.
# ----------------------------------------------------------------------------------------------------------------
qt_add_executable(cardspot-desktop
    src/main.cpp
    src/app_paths.cpp
    src/main_window.cpp
    src/now_panel.cpp
    src/heard_model.cpp
    src/preferences_dialog.cpp
    src/status_light.cpp)
target_link_libraries(cardspot-desktop PRIVATE cardspot_engine Qt6::Widgets)
if(CARDSPOT_BLUETOOTH)
    target_sources(cardspot-desktop PRIVATE src/ble_modem.cpp)
    target_link_libraries(cardspot-desktop PRIVATE Qt6::Bluetooth)
    target_compile_definitions(cardspot-desktop PRIVATE CARDSPOT_BLUETOOTH)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        target_sources(cardspot-desktop PRIVATE src/bluez_pair.cpp)
        target_link_libraries(cardspot-desktop PRIVATE Qt6::DBus)
    endif()
endif()
target_compile_definitions(cardspot-desktop PRIVATE
    CARDSPOT_SOURCE_ASSETS="${CARDSPOT_ROOT}/assets"
    CARDSPOT_INSTALL_DATADIR="${CMAKE_INSTALL_PREFIX}/share/cardspot")
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(cardspot-desktop PRIVATE -Wall -Wextra)
endif()

# Flags and the app icon go into the binary; the DMR ID list and P25 voice prompts are installed beside it.
file(GLOB FLAG_FILES CONFIGURE_DEPENDS "${CARDSPOT_ROOT}/assets/images/flags/*.png")
qt_add_resources(cardspot-desktop images
    PREFIX "/"
    BASE "${CARDSPOT_ROOT}/assets/images"
    FILES ${FLAG_FILES} "${CARDSPOT_ROOT}/assets/images/cardspot.png")

# macOS: a CardSpot.app bundle with the icon, the DMR ID list and the P25 voice prompts inside it. Bundle Qt into it
# with macdeployqt afterwards (see .github/workflows/build-desktop.yml).
if(APPLE)
    enable_language(OBJCXX)
    # Qt asks macOS for Bluetooth through a static permission plugin. qt_add_executable links it when the Info.plist
    # has NSBluetoothAlwaysUsageDescription; link it by name as well, in case that check misses. Without it Qt reports
    # Bluetooth as refused and macOS never shows its prompt.
    if(NOT CARDSPOT_BLUETOOTH)
        # nothing to ask for
    elseif(TARGET Qt6::QDarwinBluetoothPermissionPlugin)
        target_link_libraries(cardspot-desktop PRIVATE Qt6::QDarwinBluetoothPermissionPlugin)
    else()
        message(WARNING "Qt6::QDarwinBluetoothPermissionPlugin not found: Bluetooth will be refused on macOS")
    endif()
    target_sources(cardspot-desktop PRIVATE src/mac_activity.mm src/mac_window.mm)
    target_link_libraries(cardspot-desktop PRIVATE "-framework Foundation" "-framework AppKit")
    set_target_properties(cardspot-desktop PROPERTIES
        OUTPUT_NAME "CardSpot"
        MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/packaging/Info.plist.in"
        MACOSX_BUNDLE_BUNDLE_NAME "CardSpot"
        MACOSX_BUNDLE_GUI_IDENTIFIER "io.github.mrjoshmurray.cardspot"
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
        MACOSX_BUNDLE_ICON_FILE "CardSpot.icns")
    find_program(ICONUTIL iconutil)
    find_program(SIPS sips)
    if(ICONUTIL AND SIPS)
        # The app icon, made from the 256 px PNG: iconutil wants a folder of standard sizes.
        set(iconset "${CMAKE_CURRENT_BINARY_DIR}/CardSpot.iconset")
        set(icns "${CMAKE_CURRENT_BINARY_DIR}/CardSpot.icns")
        set(png "${CARDSPOT_ROOT}/assets/images/cardspot.png")
        add_custom_command(OUTPUT "${icns}"
            COMMAND ${CMAKE_COMMAND} -E make_directory "${iconset}"
            COMMAND ${SIPS} -z 16 16 "${png}" --out "${iconset}/icon_16x16.png" > /dev/null
            COMMAND ${SIPS} -z 32 32 "${png}" --out "${iconset}/icon_16x16@2x.png" > /dev/null
            COMMAND ${SIPS} -z 32 32 "${png}" --out "${iconset}/icon_32x32.png" > /dev/null
            COMMAND ${SIPS} -z 64 64 "${png}" --out "${iconset}/icon_32x32@2x.png" > /dev/null
            COMMAND ${SIPS} -z 128 128 "${png}" --out "${iconset}/icon_128x128.png" > /dev/null
            COMMAND ${SIPS} -z 256 256 "${png}" --out "${iconset}/icon_128x128@2x.png" > /dev/null
            COMMAND ${SIPS} -z 256 256 "${png}" --out "${iconset}/icon_256x256.png" > /dev/null
            COMMAND ${ICONUTIL} -c icns "${iconset}" -o "${icns}"
            DEPENDS "${png}"
            VERBATIM)
        target_sources(cardspot-desktop PRIVATE "${icns}")
        set_source_files_properties("${icns}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    endif()
    add_custom_command(TARGET cardspot-desktop POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_BUNDLE_CONTENT_DIR:cardspot-desktop>/Resources/data"
        COMMAND ${CMAKE_COMMAND} -E copy "${CARDSPOT_ROOT}/assets/data/DMRIds.dat"
                "$<TARGET_BUNDLE_CONTENT_DIR:cardspot-desktop>/Resources/data/DMRIds.dat"
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${CARDSPOT_ROOT}/assets/data/P25Audio"
                "$<TARGET_BUNDLE_CONTENT_DIR:cardspot-desktop>/Resources/data/P25Audio"
        VERBATIM)
endif()

include(GNUInstallDirs)
install(TARGETS cardspot-desktop RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} BUNDLE DESTINATION .)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    install(FILES "${CARDSPOT_ROOT}/assets/data/DMRIds.dat" DESTINATION ${CMAKE_INSTALL_DATADIR}/cardspot/data)
    install(DIRECTORY "${CARDSPOT_ROOT}/assets/data/P25Audio" DESTINATION ${CMAKE_INSTALL_DATADIR}/cardspot/data)
    install(FILES packaging/cardspot-desktop.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
    install(FILES "${CARDSPOT_ROOT}/assets/images/cardspot.png"
            DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/256x256/apps RENAME cardspot-desktop.png)
    install(FILES "${CARDSPOT_ROOT}/config/99-cardspot.rules" DESTINATION /lib/udev/rules.d)
endif()

# ----------------------------------------------------------------------------------------------------------------
# A .deb for Debian, Ubuntu and Kubuntu: cpack -G DEB in the build folder (configure with -DCMAKE_INSTALL_PREFIX=/usr).
# ----------------------------------------------------------------------------------------------------------------
set(CPACK_PACKAGE_NAME "cardspot-desktop")
set(CPACK_PACKAGE_VENDOR "Josh Murray")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "DMR, P25 and POCSAG hotspot for an MMDVM modem")
set(CPACK_PACKAGE_HOMEPAGE_URL "https://github.com/MrJoshMurray/CardSpot")
set(CPACK_PACKAGE_CONTACT "MrJoshMurray <22678043+MrJoshMurray@users.noreply.github.com>")
set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
# Written by hand rather than worked out from the build machine: Ubuntu 24.04 calls the Qt libraries libqt6*6t64 and
# 26.04 calls them libqt6*6 again, and either will do (Qt 6 keeps working with newer 6.x releases).
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS OFF)
set(CPACK_DEBIAN_PACKAGE_DEPENDS
    "libc6 (>= 2.38), libstdc++6 (>= 13.1), libgcc-s1, libqt6core6t64 (>= 6.4) | libqt6core6 (>= 6.4), libqt6gui6t64 (>= 6.4) | libqt6gui6 (>= 6.4), libqt6widgets6t64 (>= 6.4) | libqt6widgets6 (>= 6.4), curl")
set(CPACK_DEBIAN_PACKAGE_RECOMMENDS "fonts-liberation")   # Arial-compatible fonts
set(CPACK_DEBIAN_PACKAGE_SECTION "hamradio")
set(CPACK_DEBIAN_PACKAGE_DESCRIPTION "DMR, P25 and POCSAG hotspot for an MMDVM modem\n CardSpot runs MMDVMHost, P25Gateway and DAPNETGateway (by Jonathan Naylor G4KLX)\n in one desktop app, for an MMDVM hat or modem plugged in over USB.")
set(CPACK_DEBIAN_PACKAGE_CONTROL_EXTRA "${CMAKE_CURRENT_SOURCE_DIR}/packaging/postinst")
include(CPack)
