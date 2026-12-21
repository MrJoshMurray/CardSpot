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

project(cardspot-desktop VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

set(CARDSPOT_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/..")
cmake_path(NORMAL_PATH CARDSPOT_ROOT)

find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets)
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
add_executable(cardspot-desktop
    src/main.cpp
    src/app_paths.cpp
    src/main_window.cpp
    src/now_panel.cpp
    src/heard_model.cpp
    src/preferences_dialog.cpp
    src/status_light.cpp)
target_link_libraries(cardspot-desktop PRIVATE cardspot_engine Qt6::Widgets)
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

include(GNUInstallDirs)
install(TARGETS cardspot-desktop RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES "${CARDSPOT_ROOT}/assets/data/DMRIds.dat" DESTINATION ${CMAKE_INSTALL_DATADIR}/cardspot/data)
install(DIRECTORY "${CARDSPOT_ROOT}/assets/data/P25Audio" DESTINATION ${CMAKE_INSTALL_DATADIR}/cardspot/data)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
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
set(CPACK_DEBIAN_PACKAGE_RECOMMENDS "fonts-liberation")   # Arial-compatible, if Arial itself is not installed
set(CPACK_DEBIAN_PACKAGE_SECTION "hamradio")
set(CPACK_DEBIAN_PACKAGE_DESCRIPTION "DMR, P25 and POCSAG hotspot for an MMDVM modem\n CardSpot runs MMDVMHost, P25Gateway and DAPNETGateway (by Jonathan Naylor G4KLX)\n in one desktop app, for an MMDVM hat or modem plugged in over USB.")
set(CPACK_DEBIAN_PACKAGE_CONTROL_EXTRA "${CMAKE_CURRENT_SOURCE_DIR}/packaging/postinst")
include(CPack)
