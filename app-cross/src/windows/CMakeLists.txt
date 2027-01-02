# Package configuration and identity shared by generated artifacts.
set(PASSEPARTOUT_NAME "Passepartout")
set(PASSEPARTOUT_TUNNEL_NAME "${PASSEPARTOUT_NAME}Tunnel")
set(PASSEPARTOUT_DISPLAY_NAME "${PASSEPARTOUT_NAME}")
set(PASSEPARTOUT_PACKAGE_DESCRIPTION "${PASSEPARTOUT_NAME}")
set(PASSEPARTOUT_PACKAGE_NAME "${PASSEPARTOUT_NAME}" CACHE STRING "MSIX package identity name")
set(PASSEPARTOUT_APPLICATION_ID "${PASSEPARTOUT_NAME}")
set(PASSEPARTOUT_PACKAGE_PUBLISHER_DISPLAY_NAME "${PASSEPARTOUT_NAME}" CACHE STRING "MSIX publisher display name")
set(PASSEPARTOUT_BACKGROUND_TASK "${PASSEPARTOUT_TUNNEL_NAME}.BackgroundTask")
get_filename_component(PASSEPARTOUT_PACKAGE_LOGO "${PASSEPARTOUT_APP_ICON}" NAME)
set(PASSEPARTOUT_PACKAGE_VERSION "${PASSEPARTOUT_APP_VERSION}.0" CACHE STRING "Four-part MSIX identity, independent of the application build")
set(PASSEPARTOUT_PACKAGE_PUBLISHER "CN=${PASSEPARTOUT_PACKAGE_PUBLISHER_DISPLAY_NAME}" CACHE STRING "MSIX publisher matching the signing certificate")

if(NOT PASSEPARTOUT_PACKAGE_VERSION MATCHES "^[0-9]+\\.[0-9]+\\.[0-9]+\\.[0-9]+$")
    message(FATAL_ERROR "PASSEPARTOUT_PACKAGE_VERSION must be a four-part numeric version")
endif()
# Escape presentation/identity strings for XML and the generated C++ header.
foreach(name IN ITEMS NAME DISPLAY_NAME TUNNEL_NAME PACKAGE_DESCRIPTION PACKAGE_NAME APPLICATION_ID
        PACKAGE_PUBLISHER_DISPLAY_NAME BACKGROUND_TASK PACKAGE_LOGO PACKAGE_PUBLISHER)
    set(value "${PASSEPARTOUT_${name}}")
    string(REPLACE "&" "&amp;" value "${value}")
    string(REPLACE "<" "&lt;" value "${value}")
    string(REPLACE "\"" "&quot;" value "${value}")
    set(PASSEPARTOUT_${name}_XML "${value}")
    set(value "${PASSEPARTOUT_${name}}")
    string(REPLACE "\\" "\\\\" value "${value}")
    string(REPLACE "\"" "\\\"" value "${value}")
    set(PASSEPARTOUT_${name}_CPP "${value}")
endforeach()

set(PASSEPARTOUT_TUNNEL_FILE "$<TARGET_FILE_NAME:passepartout-tunnel>")
set(PASSEPARTOUT_TUNNEL_HOST_FILE "$<TARGET_FILE_NAME:passepartout-tunnel-host>")
add_subdirectory(tunnel)
add_subdirectory(frontend)

# Full application package: desktop activation, MSIX manifest, and assets.
set(PASSEPARTOUT_FRONTEND_FILE "$<TARGET_FILE_NAME:passepartout-frontend>")

configure_file("AppxManifest.xml.in"
    "${PROJECT_BINARY_DIR}/AppxManifest.xml.in" @ONLY)
file(GENERATE OUTPUT "${PROJECT_BINARY_DIR}/AppxManifest.xml"
    INPUT "${PROJECT_BINARY_DIR}/AppxManifest.xml.in")
install(FILES "${PROJECT_BINARY_DIR}/AppxManifest.xml"
    DESTINATION .
)
install(FILES "${PASSEPARTOUT_APP_ICON}" DESTINATION .)
