# Desktop application
include("${CMAKE_CURRENT_LIST_DIR}/cmake/core.cmake")
add_executable(passepartout ${APP_SOURCES})
target_link_partout_runtime(passepartout)
target_link_libraries(passepartout PRIVATE passepartout-core)

# Embed the package logo so desktop icons do not depend on runtime file paths.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${PASSEPARTOUT_APP_ICON}")
file(READ "${PASSEPARTOUT_APP_ICON}" APP_ICON_HEX HEX)
string(REGEX REPLACE "(..)" "0x\\1," APP_ICON_BYTES "${APP_ICON_HEX}")
configure_file("src/ui/theme/AppIconResource.h.in"
    "${CMAKE_CURRENT_BINARY_DIR}/generated/AppIconResource.h" @ONLY)

include("${CMAKE_CURRENT_LIST_DIR}/cmake/wx.cmake")
if(WIN32)
    set_target_properties(passepartout PROPERTIES WIN32_EXECUTABLE ON)
    windows_configure_winrt(passepartout)
    target_compile_options(passepartout PRIVATE /utf-8)
    install(FILES "$<TARGET_PDB_FILE:passepartout>"
        DESTINATION . CONFIGURATIONS Debug RelWithDebInfo OPTIONAL
    )
endif()
target_precompile_headers(passepartout PRIVATE <wx/wx.h> <partout/shared/Json.h>)

option(PASSEPARTOUT_TEST_UI "Build native wxWidgets presentation regression tests" OFF)
if(PASSEPARTOUT_TEST_UI)
    add_executable(passepartout-ui-test
        src/ui/app/ProfileListView.cc
        src/ui/extensions/StateObserver.cc
        tests/ThemeDetails.cc tests/ErrorPipeline.cc tests/ObservableFixture.cc
        src/ui/platform/Presentation.cc src/ui/settings/SettingsView.cc src/ui/diagnostics/IssueReportView.cc
        src/ui/profile/ModuleDetailView.cc src/ui/profile/modules/DNSView.cc
        src/ui/profile/modules/IPView.cc src/ui/profile/modules/HTTPProxyView.cc
        src/ui/profile/modules/OpenVPNView.cc src/ui/profile/modules/WireGuardView.cc
        src/ui/theme/Theme.cc src/ui/theme/ThemeList.cc
        src/ui/theme/ThemeDetailView.cc src/ui/theme/ThemeLongContent.cc
        src/ui/theme/ThemeButtonRow.cc src/ui/theme/ThemeModal.cc
        src/ui/theme/ThemeContentLink.cc src/ui/extensions/Models+UI.cc
        src/strings/Strings.cc)
    target_compile_features(passepartout-ui-test PRIVATE cxx_std_17)
    target_link_libraries(passepartout-ui-test PRIVATE passepartout-core)
    if(MSVC)
        target_compile_options(passepartout-ui-test PRIVATE /utf-8)
    endif()
    target_include_directories(passepartout-ui-test PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
    if(WIN32)
        target_sources(passepartout-ui-test PRIVATE src/ui/platform/WindowsURLLauncher.cc)
        target_link_windows_wxwidgets(passepartout-ui-test)
        windows_copy_runtime_dlls(passepartout-ui-test)
    else()
        target_link_system_wxwidgets(passepartout-ui-test)
    endif()
    enable_testing()
    add_test(NAME passepartout-ui COMMAND passepartout-ui-test)
    set_tests_properties(passepartout-ui PROPERTIES TIMEOUT 60)
endif()

if(APPLE)
    set_target_properties(passepartout PROPERTIES
        MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_BUNDLE_NAME "Passepartout"
        MACOSX_BUNDLE_GUI_IDENTIFIER "io.partout.passepartout.cross"
    )
endif()

install(TARGETS passepartout
    RUNTIME DESTINATION .
    BUNDLE DESTINATION .
)
if(APPLE)
    # Bundle the installed Partout runtime and wxWidgets dependencies.
    install(CODE [[
        include(BundleUtilities)
        fixup_bundle("${CMAKE_INSTALL_PREFIX}/passepartout.app" ""
            "${CMAKE_INSTALL_PREFIX};$<TARGET_PROPERTY:wxWidgets::wxWidgets,INTERFACE_LINK_DIRECTORIES>")
    ]])
endif()
