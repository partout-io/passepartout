add_executable(passepartout-frontend WIN32
    Main.cc
    Frontend.manifest
    VpnProfiles.cc
)
configure_file("PackageConstants.h.in" "PackageConstants.h" @ONLY)
windows_configure_appcontainer(passepartout-frontend)

target_include_directories(passepartout-frontend PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_compile_features(passepartout-frontend PRIVATE cxx_std_20)
target_compile_options(passepartout-frontend PRIVATE /utf-8)
target_link_libraries(passepartout-frontend PRIVATE user32 advapi32)
if(TARGET Partout::Models)
    target_sources(passepartout-frontend PRIVATE ../shared/ProfileConfiguration.cc)
    target_link_libraries(passepartout-frontend PRIVATE Partout::Models)
endif()

install(TARGETS passepartout-frontend RUNTIME DESTINATION .)
install(FILES "$<TARGET_PDB_FILE:passepartout-frontend>"
    DESTINATION . CONFIGURATIONS Debug RelWithDebInfo OPTIONAL
)
