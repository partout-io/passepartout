add_executable(passepartout-tunnel-host WIN32 Host.cc)
option(PASSEPARTOUT_BUILD_WAIT_FOR_DEBUGGER "Wait up to 30 seconds for a debugger before VPN plugin initialization (Debug only)" OFF)
if(PASSEPARTOUT_BUILD_WAIT_FOR_DEBUGGER)
    target_compile_definitions(passepartout-tunnel-host PRIVATE $<$<CONFIG:Debug>:PASSEPARTOUT_BUILD_WAIT_FOR_DEBUGGER>)
endif()

option(PASSEPARTOUT_BUILD_NOP_TUNNEL "Use the Windows no-op VPN plugin for lifecycle testing" OFF)
add_library(passepartout-tunnel SHARED "tunnel.def")
if(PASSEPARTOUT_BUILD_NOP_TUNNEL)
    target_sources(passepartout-tunnel PRIVATE "TunnelNOP.cc")
else()
    target_sources(passepartout-tunnel PRIVATE "Tunnel.cc")
    target_link_partout_runtime(passepartout-tunnel)
endif()
foreach(TUNNEL_TARGET IN ITEMS passepartout-tunnel passepartout-tunnel-host)
    set_target_properties(${TUNNEL_TARGET} PROPERTIES
        CXX_STANDARD 20
        CXX_STANDARD_REQUIRED ON
        CXX_EXTENSIONS OFF
        ARCHIVE_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}"
    )
    windows_configure_appcontainer(${TUNNEL_TARGET})
    # Restrict the VPN components to the app API family. The frontend uses desktop Win32 APIs.
    target_compile_definitions(${TUNNEL_TARGET} PRIVATE WINAPI_FAMILY=WINAPI_FAMILY_APP)
endforeach()
target_compile_options(passepartout-tunnel PRIVATE /utf-8)
target_link_options(passepartout-tunnel PRIVATE /OPT:REF)
set_target_properties(passepartout-tunnel PROPERTIES
    PREFIX ""
)

# The AppContainer CRT import libraries resolve to the VCLibs framework DLLs.
get_filename_component(TUNNEL_COMPILER_DIR "${CMAKE_CXX_COMPILER}" DIRECTORY)
get_filename_component(TUNNEL_STORE_LIB_DIR
    "${TUNNEL_COMPILER_DIR}/../../../lib/${PASSEPARTOUT_WINDOWS_ARCH}/store" ABSOLUTE)
if(NOT EXISTS "${TUNNEL_STORE_LIB_DIR}/msvcrt.lib")
    message(FATAL_ERROR "MSVC AppContainer libraries are missing: ${TUNNEL_STORE_LIB_DIR}")
endif()
target_link_directories(passepartout-tunnel BEFORE PRIVATE "${TUNNEL_STORE_LIB_DIR}")

add_dependencies(passepartout-tunnel-host passepartout-tunnel)
install(TARGETS passepartout-tunnel-host passepartout-tunnel
    RUNTIME DESTINATION .
)

configure_file("PackageConstants.h.in"
    "${PROJECT_BINARY_DIR}/PackageConstants.h.in" @ONLY)
file(GENERATE OUTPUT "${PROJECT_BINARY_DIR}/generated/$<CONFIG>/PackageConstants.h"
    INPUT "${PROJECT_BINARY_DIR}/PackageConstants.h.in")
foreach(target IN ITEMS passepartout-tunnel-host passepartout-tunnel)
    target_include_directories(${target} PRIVATE "${PROJECT_BINARY_DIR}/generated/$<CONFIG>")
endforeach()
