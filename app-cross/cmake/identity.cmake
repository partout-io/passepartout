set(PASSEPARTOUT_NAME "Passepartout")

# App version and shared builds/<build> identity are independent of MSIX revisions.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_LIST_DIR}/../version.txt" "${CMAKE_CURRENT_LIST_DIR}/../build.txt")
file(READ "${CMAKE_CURRENT_LIST_DIR}/../version.txt" PASSEPARTOUT_APP_VERSION)
file(READ "${CMAKE_CURRENT_LIST_DIR}/../build.txt" PASSEPARTOUT_APP_BUILD)
string(STRIP "${PASSEPARTOUT_APP_VERSION}" PASSEPARTOUT_APP_VERSION)
string(STRIP "${PASSEPARTOUT_APP_BUILD}" PASSEPARTOUT_APP_BUILD)
if(NOT PASSEPARTOUT_APP_VERSION MATCHES "^[0-9]+\\.[0-9]+\\.[0-9]+$")
    message(FATAL_ERROR "App version must contain three numeric components")
endif()
if(NOT PASSEPARTOUT_APP_BUILD MATCHES "^[1-9][0-9]*$" OR PASSEPARTOUT_APP_BUILD GREATER 2147483647)
    message(FATAL_ERROR "App build must be a positive 32-bit integer")
endif()

# Common version information.
add_library(passepartout-identity INTERFACE)
target_compile_definitions(passepartout-identity INTERFACE
    PASSEPARTOUT_APP_VERSION="${PASSEPARTOUT_APP_VERSION}"
    PASSEPARTOUT_APP_BUILD=${PASSEPARTOUT_APP_BUILD})
