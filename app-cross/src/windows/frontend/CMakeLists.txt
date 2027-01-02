add_executable(passepartout-frontend WIN32 Main.cc Frontend.manifest)
configure_file("PackageConstants.h.in" "PackageConstants.h" @ONLY)
target_include_directories(passepartout-frontend PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_compile_features(passepartout-frontend PRIVATE cxx_std_20)
windows_configure_appcontainer(passepartout-frontend)
target_compile_options(passepartout-frontend PRIVATE /utf-8)
target_link_libraries(passepartout-frontend PRIVATE user32 advapi32)
# The standalone manifest test builds only the entry point without Partout.
if(TARGET Partout::Platform)
    target_sources(passepartout-frontend PRIVATE VpnProfiles.cc ../shared/Apartment.cc ../shared/ProfileConfiguration.cc)
    target_link_libraries(passepartout-frontend PRIVATE Partout::Platform)
endif()

install(TARGETS passepartout-frontend RUNTIME DESTINATION .)
install(FILES "$<TARGET_PDB_FILE:passepartout-frontend>"
    DESTINATION . CONFIGURATIONS Debug RelWithDebInfo OPTIONAL
)
