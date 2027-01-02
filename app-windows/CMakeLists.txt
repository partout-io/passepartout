cmake_minimum_required(VERSION 3.28)
project(Passepartout LANGUAGES C CXX)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)

if(NOT WIN32)
    message(FATAL_ERROR "app-windows requires a Windows target")
endif()

# Resources and output paths.
set(PASSEPARTOUT_APP_ICON "${CMAKE_CURRENT_SOURCE_DIR}/../app-cross/logo.png")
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
set(PP_BUILD_WINRT ON)
set(PP_BUILD_USE_OPENSSL OFF)
set(PP_BUILD_USE_MBEDTLS ON)
add_subdirectory(../partout partout)

# Set after Partout to keep its outputs separate.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${PASSEPARTOUT_BUILD_OUTPUT}")

function(target_link_partout_runtime target)
    target_link_libraries(${target} PRIVATE Partout::Partout)
endfunction()

include(../app-cross/cmake/windows.cmake)
include(../app-cross/cmake/identity.cmake)
include(cmake/package.cmake)
