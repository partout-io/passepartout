cmake_minimum_required(VERSION 3.28)
project(PassepartoutCrossTests LANGUAGES NONE)

enable_testing()

if(WIN32)
    enable_language(CXX)
    set(CMAKE_MSVC_RUNTIME_LIBRARY MultiThreadedDLL)
    set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
    include(../cmake/windows.cmake)

    add_subdirectory(../../partout partout)

    add_executable(passepartout-profile-configuration-test
        windows/ProfileConfiguration.cc ../src/windows/shared/ProfileConfiguration.cc)
    target_compile_options(passepartout-profile-configuration-test PRIVATE /utf-8 /UNDEBUG)
    windows_configure_winrt(passepartout-profile-configuration-test)
    target_link_libraries(passepartout-profile-configuration-test PRIVATE Partout::Core)
    windows_copy_runtime_dlls(passepartout-profile-configuration-test)
    add_test(NAME passepartout-profile-configuration COMMAND passepartout-profile-configuration-test)

    find_program(TEST_POWERSHELL NAMES powershell.exe REQUIRED)
    add_test(NAME passepartout-development-registration
        COMMAND "${TEST_POWERSHELL}" -NoProfile -NonInteractive -ExecutionPolicy Bypass
            -File "${CMAKE_CURRENT_SOURCE_DIR}/windows/development-registration.ps1")
    # CTest may inherit PowerShell 7 module paths from CI. Let Windows
    # PowerShell construct its own paths instead of loading incompatible modules.
    set_tests_properties(passepartout-development-registration PROPERTIES
        ENVIRONMENT_MODIFICATION "PSModulePath=unset:")
endif()
