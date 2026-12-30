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
    target_compile_definitions(${target} PRIVATE NOMINMAX)
    target_compile_options(${target} PRIVATE /EHsc /permissive-)
    target_link_libraries(${target} PRIVATE windowsapp runtimeobject)
endfunction()

function(windows_configure_appcontainer target)
    windows_configure_winrt(${target})
    target_compile_definitions(${target} PRIVATE
        UNICODE _UNICODE WINRT_LEAN_AND_MEAN WINAPI_FAMILY=WINAPI_FAMILY_APP)
    target_compile_options(${target} PRIVATE /W4)
    target_link_options(${target} PRIVATE /APPCONTAINER)
endfunction()

function(windows_copy_runtime_dlls target)
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_RUNTIME_DLLS:${target}> $<TARGET_FILE_DIR:${target}>
        COMMAND_EXPAND_LISTS)
endfunction()
