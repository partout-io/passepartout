add_executable(passepartout-manager WIN32 Main.cc Manager.manifest)
target_compile_features(passepartout-manager PRIVATE cxx_std_20)
windows_configure_appcontainer(passepartout-manager)
target_compile_options(passepartout-manager PRIVATE /utf-8)
target_link_libraries(passepartout-manager PRIVATE user32 advapi32)

install(TARGETS passepartout-manager RUNTIME DESTINATION .)
install(FILES "$<TARGET_PDB_FILE:passepartout-manager>"
    DESTINATION . CONFIGURATIONS Debug RelWithDebInfo OPTIONAL
)
