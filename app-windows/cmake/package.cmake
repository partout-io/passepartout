# Package configuration and identity shared by generated artifacts.
set(PASSEPARTOUT_APPLICATION_ID "${PASSEPARTOUT_NAME}")
set(PASSEPARTOUT_DISPLAY_NAME "${PASSEPARTOUT_NAME}")
set(PASSEPARTOUT_PACKAGE_DESCRIPTION "${PASSEPARTOUT_NAME}")
set(PASSEPARTOUT_PACKAGE_NAME "${PASSEPARTOUT_NAME}" CACHE STRING "MSIX package identity name")
set(PASSEPARTOUT_PACKAGE_PUBLISHER_DISPLAY_NAME "${PASSEPARTOUT_NAME}" CACHE STRING "MSIX publisher display name")
get_filename_component(PASSEPARTOUT_PACKAGE_LOGO "${PASSEPARTOUT_APP_ICON}" NAME)
set(PASSEPARTOUT_PACKAGE_VERSION "${PASSEPARTOUT_APP_VERSION}.0" CACHE STRING "Four-part MSIX identity, independent of the application build")
set(PASSEPARTOUT_PACKAGE_PUBLISHER "CN=${PASSEPARTOUT_PACKAGE_PUBLISHER_DISPLAY_NAME}" CACHE STRING "MSIX publisher matching the signing certificate")

if(NOT PASSEPARTOUT_PACKAGE_VERSION MATCHES "^[0-9]+\\.[0-9]+\\.[0-9]+\\.[0-9]+$")
    message(FATAL_ERROR "PASSEPARTOUT_PACKAGE_VERSION must be a four-part numeric version")
endif()

set(PASSEPARTOUT_LOGS_DIRECTORY "logs")
set(PASSEPARTOUT_LOG_FORMAT "%t - %c %m")
set(PASSEPARTOUT_LOG_LEVEL "Info")
set(PASSEPARTOUT_LOG_MAX_FILE_BYTES 500000)
set(PASSEPARTOUT_LOG_MAX_AGE_SECONDS 86400)
set(PASSEPARTOUT_LOG_PRIVATE_DATA false)

set(PASSEPARTOUT_TUNNEL_NAME "${PASSEPARTOUT_NAME}Tunnel")
set(PASSEPARTOUT_TUNNEL_TASK "${PASSEPARTOUT_TUNNEL_NAME}.BackgroundTask")
set(PASSEPARTOUT_TUNNEL_FILE "passepartout-tunnel.dll")
set(PASSEPARTOUT_TUNNEL_HOST_FILE "$<TARGET_FILE_NAME:passepartout-tunnel-host>")
include("${CMAKE_CURRENT_LIST_DIR}/PackageConstants.cmake")
add_subdirectory(src/tunnel)
add_subdirectory(src/frontend)

# Full application package: desktop activation, MSIX manifest, and assets.
windows_architecture(PASSEPARTOUT_WINDOWS_ARCH)
set(PASSEPARTOUT_FRONTEND_FILE "$<TARGET_FILE_NAME:passepartout-frontend>")

configure_file("AppxManifest.xml.in"
    "${PROJECT_BINARY_DIR}/AppxManifest.xml.in" @ONLY)
file(GENERATE OUTPUT "${PROJECT_BINARY_DIR}/AppxManifest.xml"
    INPUT "${PROJECT_BINARY_DIR}/AppxManifest.xml.in")
install(FILES "${PROJECT_BINARY_DIR}/AppxManifest.xml"
    DESTINATION .
)
install(FILES "${PASSEPARTOUT_APP_ICON}" DESTINATION .)
