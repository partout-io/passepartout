cmake_minimum_required(VERSION 3.28)
project(Passepartout LANGUAGES C CXX)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)

option(PASSEPARTOUT_BUILD_WX "Build the wxWidgets desktop application" OFF)

# Resources and output paths.
set(PASSEPARTOUT_APP_ICON "${CMAKE_CURRENT_SOURCE_DIR}/logo.png")
if(NOT PASSEPARTOUT_BUILD_OUTPUT)
    set(PASSEPARTOUT_BUILD_OUTPUT "${CMAKE_CURRENT_BINARY_DIR}")
endif()

# Install shared runtimes beside the app and tunnel executables.
set(CMAKE_INSTALL_BINDIR ".")
set(CMAKE_INSTALL_LIBDIR ".")

# Partout configuration
include(../cmake/prebuilts.cmake)
set(PP_BUILD_OUTPUT "${PASSEPARTOUT_BUILD_OUTPUT}")
set(PP_BUILD_USE_OPENVPN ON)
set(PP_BUILD_USE_WIREGUARD ON)
set(PP_BUILD_USE_OPENSSL ON)
set(PP_BUILD_USE_MBEDTLS ON)
if(WIN32)
    set(PP_BUILD_WINRT ON)
    # Use native backend on Windows (BCrypt + MbedTLS).
    set(PP_BUILD_USE_OPENSSL OFF)
elseif(UNIX AND NOT APPLE AND NOT ANDROID)
    # Prefer system OpenSSL on UNIX, normally available.
    set(PP_BUILD_USE_MBEDTLS OFF)
endif()
if(PASSEPARTOUT_BUILD_WX)
    set(PP_BUILD_CPP_RUNTIME ON)
endif()
add_subdirectory(../partout partout)

# Set after Partout to keep its outputs separate.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${PASSEPARTOUT_BUILD_OUTPUT}")

# Platform configuration
if(WIN32)
    include(cmake/windows.cmake)
endif()

# Link Partout and configure platform-specific runtime search paths.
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

# Platform-specific targets
include(cmake/identity.cmake)
if(WIN32)
    include(../app-windows/cmake/package.cmake)
else()
    add_subdirectory(src/posix)
endif()

# Legacy wxWidgets app
if(PASSEPARTOUT_BUILD_WX)
    add_subdirectory(wx)
    if(PASSEPARTOUT_TEST_UI)
        enable_testing()
    endif()
endif()