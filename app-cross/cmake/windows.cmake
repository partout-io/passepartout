include_guard(DIRECTORY)

function(windows_architecture output)
    string(TOLOWER "${CMAKE_CXX_COMPILER_ARCHITECTURE_ID}" arch)
    if(arch MATCHES "^(x64|amd64)$")
        set(arch x64)
    elseif(NOT arch STREQUAL "arm64")
        message(FATAL_ERROR "Unsupported Windows architecture: ${arch}")
    endif()
    set(${output} "${arch}" PARENT_SCOPE)
endfunction()

function(windows_configure_msvc_cpp target)
    target_compile_options(${target} PRIVATE /EHsc /permissive- /utf-8 /W4)
endfunction()

function(windows_configure_winrt target)
    set_target_properties(${target} PROPERTIES MSVC_RUNTIME_LIBRARY MultiThreadedDLL)
    target_compile_features(${target} PRIVATE cxx_std_20)
    target_compile_definitions(${target} PRIVATE NOMINMAX)
    target_compile_options(${target} PRIVATE /EHsc /permissive-)
    target_link_libraries(${target} PRIVATE windowsapp runtimeobject)
endfunction()

function(windows_configure_appcontainer target)
    windows_configure_winrt(${target})
    # AppContainer CRT libraries do not supply the desktop /RTC helpers.
    set_target_properties(${target} PROPERTIES MSVC_RUNTIME_CHECKS "")
    target_compile_definitions(${target} PRIVATE UNICODE _UNICODE WINRT_LEAN_AND_MEAN)
    target_compile_options(${target} PRIVATE /W4)
    target_link_options(${target} PRIVATE /APPCONTAINER)

    # Use the AppContainer CRT supplied by the Microsoft.VCLibs framework.
    windows_architecture(arch)
    get_filename_component(compiler_dir "${CMAKE_CXX_COMPILER}" DIRECTORY)
    get_filename_component(store_lib_dir "${compiler_dir}/../../../lib/${arch}/store" ABSOLUTE)
    if(NOT EXISTS "${store_lib_dir}/msvcrt.lib")
        message(FATAL_ERROR "MSVC AppContainer libraries are missing: ${store_lib_dir}")
    endif()
    target_link_directories(${target} BEFORE PRIVATE "${store_lib_dir}")
endfunction()

function(windows_copy_runtime_dlls target)
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_RUNTIME_DLLS:${target}> $<TARGET_FILE_DIR:${target}>
        COMMAND_EXPAND_LISTS)
endfunction()
