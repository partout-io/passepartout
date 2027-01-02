cmake_minimum_required(VERSION 3.28)
project(PassepartoutCrossTests LANGUAGES NONE)

enable_testing()

if(WIN32)
    enable_language(CXX)
    include(../cmake/windows.cmake)
    include(../cmake/identity.cmake)
    include(../src/windows/PackageConstants.cmake)
    add_subdirectory("../src/windows/frontend" frontend)
    add_executable(passepartout-profile-configuration-test
        windows/ProfileConfiguration.cc ../src/windows/shared/ProfileConfiguration.cc)
    target_compile_features(passepartout-profile-configuration-test PRIVATE cxx_std_20)
    target_compile_options(passepartout-profile-configuration-test PRIVATE /utf-8 /UNDEBUG)
    windows_configure_winrt(passepartout-profile-configuration-test)
    add_test(NAME passepartout-profile-configuration COMMAND passepartout-profile-configuration-test)
    find_program(TEST_POWERSHELL NAMES powershell.exe REQUIRED)
    add_test(NAME passepartout-frontend
        COMMAND "${TEST_POWERSHELL}" -NoProfile -NonInteractive -ExecutionPolicy Bypass
            -File "${CMAKE_CURRENT_SOURCE_DIR}/windows/frontend.ps1" "$<TARGET_FILE:passepartout-frontend>"
            "${PASSEPARTOUT_NAME}" "${PASSEPARTOUT_APP_VERSION}" "${PASSEPARTOUT_APP_BUILD}")
    add_test(NAME passepartout-development-registration
        COMMAND "${TEST_POWERSHELL}" -NoProfile -NonInteractive -ExecutionPolicy Bypass
            -File "${CMAKE_CURRENT_SOURCE_DIR}/windows/development-registration.ps1")
    # CTest may inherit PowerShell 7 module paths from CI. Let Windows
    # PowerShell construct its own paths instead of loading incompatible modules.
    set_tests_properties(passepartout-development-registration PROPERTIES
        ENVIRONMENT_MODIFICATION "PSModulePath=unset:")
endif()
