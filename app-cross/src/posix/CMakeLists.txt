add_executable(passepartout-tunnel tunnel.c)
target_link_partout_runtime(passepartout-tunnel)

set(APP_TARGETS passepartout-tunnel)
if(PASSEPARTOUT_BUILD_APP)
    list(APPEND APP_TARGETS passepartout)
endif()

if(APPLE)
    set_target_properties(${APP_TARGETS} PROPERTIES
        MACOSX_RPATH ON
        BUILD_WITH_INSTALL_RPATH TRUE
        INSTALL_RPATH "@loader_path"
        INSTALL_NAME_DIR "@rpath"
    )
elseif(LINUX)
    set_target_properties(${APP_TARGETS} PROPERTIES
        BUILD_RPATH "$ORIGIN"
        INSTALL_RPATH "$ORIGIN"
        SKIP_BUILD_RPATH OFF
    )
endif()

install(TARGETS passepartout-tunnel RUNTIME DESTINATION .)
