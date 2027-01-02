cmake_minimum_required(VERSION 3.28)

# CMake policies
# Select per-target MSVC runtime checks before enabling any languages.
if(POLICY CMP0184)
    cmake_policy(SET CMP0184 NEW)
endif()

# Normalize installation destinations in this project and its dependencies.
if(POLICY CMP0177)
    cmake_policy(SET CMP0177 NEW)
    set(CMAKE_POLICY_DEFAULT_CMP0177 NEW)
endif()
project(Passepartout LANGUAGES C CXX)

# No target uses C++ modules, including the C++20 WinRT bridge. Avoid
# unnecessary dyndep scanning, which can assert in Ninja on rebuilds.
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)

# Application options and output layout
option(PASSEPARTOUT_BUILD_WX "Build the wxWidgets desktop application" OFF)
set(PASSEPARTOUT_APP_ICON "${CMAKE_CURRENT_SOURCE_DIR}/logo.png")

if(NOT PASSEPARTOUT_BUILD_OUTPUT)
    set(PASSEPARTOUT_BUILD_OUTPUT "${CMAKE_CURRENT_BINARY_DIR}")
endif()

# Install shared runtimes beside the app and tunnel executables.
set(CMAKE_INSTALL_BINDIR ".")
set(CMAKE_INSTALL_LIBDIR ".")

# Use the repository's pinned dependency archives.
include("${CMAKE_CURRENT_SOURCE_DIR}/../cmake/prebuilts.cmake")

# Partout configuration
set(PP_BUILD_OUTPUT "${PASSEPARTOUT_BUILD_OUTPUT}")
if(PASSEPARTOUT_BUILD_WX)
    set(PP_BUILD_CPP_RUNTIME ON)
endif()
if(WIN32)
    # Toolchain requirements and architecture used by the vendor libraries.
    if(NOT MSVC OR CMAKE_VERSION VERSION_LESS 4.0)
        message(FATAL_ERROR "Windows requires MSVC, the Windows SDK, and CMake 4.0 or newer")
    endif()
    include(cmake/windows.cmake)
    windows_architecture(PASSEPARTOUT_WINDOWS_ARCH)

    set(CMAKE_MSVC_RUNTIME_LIBRARY MultiThreadedDLL)
    # AppContainer CRT libraries do not supply the desktop /RTC helpers.
    set(CMAKE_MSVC_RUNTIME_CHECKS "")

    # Installation prerequisites must run before Partout installs its DLLs.
    if(NOT PASSEPARTOUT_BUILD_WX)
        install(CODE [[
            message(FATAL_ERROR "Windows installations require app and plugin. Configure with PASSEPARTOUT_BUILD_WX=ON.")
        ]])
    endif()

    set(PP_BUILD_WINRT ON)
    set(PP_BUILD_USE_OPENSSL OFF)
else()
    set(PP_BUILD_USE_OPENSSL ON)
endif()
if(UNIX AND NOT APPLE AND NOT ANDROID)
    set(PP_BUILD_USE_MBEDTLS OFF)
else()
    set(PP_BUILD_USE_MBEDTLS ON)
endif()
set(PP_BUILD_USE_OPENVPN ON)
set(PP_BUILD_USE_WIREGUARD ON)

add_subdirectory(../partout partout)

# App and plugin runtime outputs share the selected directory.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${PASSEPARTOUT_BUILD_OUTPUT}")

# Runtime linkage shared by the app, POSIX tunnel, and Windows plugin.
# The Windows tunnel host loads its plugin without linking Partout directly.
function(target_link_partout_runtime target)
    target_link_libraries(${target} PRIVATE Partout::Partout)
    if(APPLE)
        set_target_properties(${target} PROPERTIES
            MACOSX_RPATH ON
            BUILD_WITH_INSTALL_RPATH TRUE
            INSTALL_RPATH "@loader_path"
            INSTALL_NAME_DIR "@rpath"
        )
    elseif(LINUX)
        set_target_properties(${target} PROPERTIES
            BUILD_RPATH "$ORIGIN"
            INSTALL_RPATH "$ORIGIN"
            SKIP_BUILD_RPATH OFF
        )
        target_link_options(${target} PRIVATE
            "LINKER:-rpath-link,${PP_BUILD_OUTPUT}/wg-go/lib"
        )
    endif()
endfunction()

if(WIN32)
    include("cmake/identity.cmake")
endif()
if(PASSEPARTOUT_BUILD_WX)
    add_subdirectory(wx)
    if(PASSEPARTOUT_TEST_UI)
        enable_testing()
    endif()
endif()

if(WIN32)
    add_subdirectory(src/windows)
else()
    add_subdirectory(src/posix)
endif()
