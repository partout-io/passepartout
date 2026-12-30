add_executable(passepartout-tunnel WIN32 Main.cc ../../shared/context/ThreadContext.cc)
option(PASSEPARTOUT_BUILD_WAIT_FOR_DEBUGGER "Wait up to 30 seconds for a debugger before VPN plugin initialization (Debug only)" OFF)
if(PASSEPARTOUT_BUILD_WAIT_FOR_DEBUGGER)
    target_compile_definitions(passepartout-tunnel PRIVATE $<$<CONFIG:Debug>:PASSEPARTOUT_BUILD_WAIT_FOR_DEBUGGER>)
endif()

option(PASSEPARTOUT_BUILD_NOP_PLUGIN "Use the Windows no-op VPN plugin for lifecycle testing" OFF)
add_library(passepartout-vpnplugin SHARED "plugin.def")
if(PASSEPARTOUT_BUILD_NOP_PLUGIN)
    target_sources(passepartout-vpnplugin PRIVATE "PluginNOP.cc")
else()
    target_sources(passepartout-vpnplugin PRIVATE "Plugin.cc")
    target_link_libraries(passepartout-vpnplugin PRIVATE passepartout-shared)
    target_link_partout_runtime(passepartout-vpnplugin)
endif()
foreach(PLUGIN_TARGET IN ITEMS passepartout-vpnplugin passepartout-tunnel)
    set_target_properties(${PLUGIN_TARGET} PROPERTIES
        CXX_STANDARD 20
        CXX_STANDARD_REQUIRED ON
        CXX_EXTENSIONS OFF
        MSVC_RUNTIME_LIBRARY MultiThreadedDLL
        MSVC_RUNTIME_CHECKS ""
        ARCHIVE_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}"
    )
    target_compile_definitions(${PLUGIN_TARGET} PRIVATE
        NOMINMAX UNICODE _UNICODE WINRT_LEAN_AND_MEAN
        WINAPI_FAMILY=WINAPI_FAMILY_APP
    )
    target_compile_options(${PLUGIN_TARGET} PRIVATE /EHsc /permissive- /W4)
    target_link_options(${PLUGIN_TARGET} PRIVATE /APPCONTAINER)
    target_link_libraries(${PLUGIN_TARGET} PRIVATE windowsapp runtimeobject)
endforeach()
target_compile_options(passepartout-vpnplugin PRIVATE /utf-8)
target_link_options(passepartout-vpnplugin PRIVATE /OPT:REF)
set_target_properties(passepartout-vpnplugin PROPERTIES
    PREFIX ""
)

# The AppContainer CRT import libraries resolve to the VCLibs framework DLLs.
get_filename_component(PLUGIN_COMPILER_DIR "${CMAKE_CXX_COMPILER}" DIRECTORY)
get_filename_component(PLUGIN_STORE_LIB_DIR
    "${PLUGIN_COMPILER_DIR}/../../../lib/${PASSEPARTOUT_WINDOWS_ARCH}/store" ABSOLUTE)
if(NOT EXISTS "${PLUGIN_STORE_LIB_DIR}/msvcrt.lib")
    message(FATAL_ERROR "MSVC AppContainer libraries are missing: ${PLUGIN_STORE_LIB_DIR}")
endif()
target_link_directories(passepartout-vpnplugin BEFORE PRIVATE "${PLUGIN_STORE_LIB_DIR}")

add_dependencies(passepartout-tunnel passepartout-vpnplugin)
install(TARGETS passepartout-tunnel passepartout-vpnplugin
    RUNTIME DESTINATION .
)

configure_file("PackageConstants.h.in"
    "${PROJECT_BINARY_DIR}/PackageConstants.h.in" @ONLY)
file(GENERATE OUTPUT "${PROJECT_BINARY_DIR}/generated/$<CONFIG>/PackageConstants.h"
    INPUT "${PROJECT_BINARY_DIR}/PackageConstants.h.in")
foreach(target IN ITEMS passepartout-tunnel passepartout-vpnplugin)
    target_include_directories(${target} PRIVATE "${PROJECT_BINARY_DIR}/generated/$<CONFIG>")
endforeach()
