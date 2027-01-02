cmake_minimum_required(VERSION 3.28)
if(POLICY CMP0184)
    cmake_policy(SET CMP0184 NEW)
endif()
# Standalone tests always use the DLL runtime, even with a toolchain override.
set(CMAKE_MSVC_RUNTIME_LIBRARY MultiThreadedDLL)
set(CMAKE_MSVC_RUNTIME_CHECKS "")
include(../../cmake/windows.cmake)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
project(PassepartoutTests LANGUAGES CXX)

# Dependencies: link application tests against the shared Partout library.
set(PP_BUILD_LIBRARY ON)
set(PP_BUILD_CPP_RUNTIME ON)
if(WIN32)
    set(PP_BUILD_WINRT ON)
endif()
set(PP_TEST_CPP_RUNTIME OFF)
set(PP_TEST_WINRT_RUNTIME OFF)
add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../../../partout" partout)

enable_testing()

include("../../cmake/identity.cmake")
include("../cmake/core.cmake")

# Keep generated C++ warning-clean in the standalone regression build.
if(MSVC)
    target_compile_options(passepartout-models PRIVATE /WX)
endif()

# Test executables
add_executable(passepartout-models-test Models.cc)
target_link_libraries(passepartout-models-test PRIVATE passepartout-models)
add_executable(passepartout-application-test MainThreadQueue.cc Application.cc ObservableFixture.cc)
target_link_libraries(passepartout-application-test PRIVATE passepartout-core)
add_executable(passepartout-editor-test MainThreadQueue.cc Editor.cc ObservableFixture.cc)
target_link_libraries(passepartout-editor-test PRIVATE passepartout-core)
add_executable(passepartout-settings-test MainThreadQueue.cc Settings.cc)
target_link_libraries(passepartout-settings-test PRIVATE passepartout-core)
add_executable(passepartout-activation-test Activation.cc
    ../src/platform/FileActivationInbox.cc)
target_link_libraries(passepartout-activation-test PRIVATE passepartout-core)
set(TEST_NAMES models application editor settings activation)
if(WIN32)
    add_executable(passepartout-windows-tunnel-test WindowsTunnel.cc)
    target_include_directories(passepartout-windows-tunnel-test PRIVATE ../../src/windows)
    target_link_libraries(passepartout-windows-tunnel-test PRIVATE passepartout-core)
    list(APPEND TEST_NAMES windows-tunnel)
endif()

# UI implementation tests require the frontend toolkit and are excluded here.

# Keep assertions enabled in every build configuration.
foreach(TEST_NAME IN LISTS TEST_NAMES)
    set(TEST_TARGET passepartout-${TEST_NAME}-test)
    if(MSVC)
        target_compile_options(${TEST_TARGET} PRIVATE /utf-8
            "/FI${CMAKE_CURRENT_LIST_DIR}/Support.h")
    else()
        target_compile_options(${TEST_TARGET} PRIVATE -UNDEBUG)
    endif()
    if(WIN32)
        windows_copy_runtime_dlls(${TEST_TARGET})
    endif()
    add_test(NAME passepartout-${TEST_NAME} COMMAND ${TEST_TARGET})
endforeach()

if(WIN32)
    # Compile adapters without wxWidgets independently of the desktop application.
    # WindowsURLLauncher owns a wxWindow and is compiled with the application.
    add_library(passepartout-windows-integration-check OBJECT
        ../src/ui/platform/WindowsConfigurationPicker.cc
        ../src/platform/FileActivation.cc
        ../src/business/platform/WindowsHttpClient.cc
        ../src/context/platform/WindowsIssueHandoff.cc)
    target_link_libraries(passepartout-windows-integration-check PRIVATE
        passepartout-core Partout::Headers)
    target_compile_features(passepartout-windows-integration-check PRIVATE cxx_std_20)
    windows_configure_msvc_cpp(passepartout-windows-integration-check)
endif()
