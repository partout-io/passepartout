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
    target_sources(passepartout-tunnel PRIVATE "Tunnel.cc" "../shared/ProfileConfiguration.cc")
    target_link_partout_runtime(passepartout-tunnel)
endif()
configure_file("PackageConstants.h.in" "PackageConstants.h" @ONLY)
foreach(TUNNEL_TARGET IN ITEMS passepartout-tunnel passepartout-tunnel-host)
    set_target_properties(${TUNNEL_TARGET} PROPERTIES
        CXX_STANDARD 20
        CXX_STANDARD_REQUIRED ON
        CXX_EXTENSIONS OFF
        ARCHIVE_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}"
    )
    target_include_directories(${TUNNEL_TARGET} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
    windows_configure_appcontainer(${TUNNEL_TARGET})
    # Restrict the VPN components to the app API family. The frontend uses desktop Win32 APIs.
    target_compile_definitions(${TUNNEL_TARGET} PRIVATE WINAPI_FAMILY=WINAPI_FAMILY_APP)
endforeach()
target_compile_options(passepartout-tunnel PRIVATE /utf-8)

add_dependencies(passepartout-tunnel-host passepartout-tunnel)
install(TARGETS passepartout-tunnel-host passepartout-tunnel
    RUNTIME DESTINATION .
)
