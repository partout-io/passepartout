include(FetchContent)
FetchContent_Declare(wtl
    URL https://api.nuget.org/v3-flatcontainer/wtl/10.1.0/wtl.10.1.0.nupkg
    URL_HASH SHA256=28aabecf3f32ca6299e94f3d41043058114d8c341e47b3d9117dfe95da6af37d
    DOWNLOAD_NAME wtl.zip
)
FetchContent_MakeAvailable(wtl)

add_executable(passepartout-frontend WIN32
    Main.cc
    MainView.cc
    ProfileListView.cc
    resources/Frontend.rc
    resources/Frontend.manifest
    VpnProfiles.cc
    ../shared/ProfileConfiguration.cc
)
configure_file("resources/PackageConstants.h.in" "resources/PackageConstants.h" @ONLY)
windows_configure_appcontainer(passepartout-frontend)

target_include_directories(passepartout-frontend PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/resources")
target_include_directories(passepartout-frontend SYSTEM PRIVATE "${wtl_SOURCE_DIR}/lib/native/include")
target_compile_options(passepartout-frontend PRIVATE /utf-8)
target_link_libraries(passepartout-frontend PRIVATE Partout::Core user32 advapi32 comctl32)

install(TARGETS passepartout-frontend RUNTIME DESTINATION .)
install(FILES "$<TARGET_PDB_FILE:passepartout-frontend>"
    DESTINATION . CONFIGURATIONS Debug RelWithDebInfo OPTIONAL
)
