# Portable application core, also used by the standalone tests.
include_guard(GLOBAL)
include("${CMAKE_CURRENT_LIST_DIR}/files.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/models.cmake")

# Shared application state and persistence
find_package(Threads REQUIRED)

set(APP_CONSTANTS_PATH "${CMAKE_CURRENT_LIST_DIR}/../../../resources/constants.json")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${APP_CONSTANTS_PATH}")
file(READ "${APP_CONSTANTS_PATH}" APP_CONSTANTS_JSON)
configure_file("${CMAKE_CURRENT_LIST_DIR}/../src/context/AppConstantsResource.h.in"
    "${CMAKE_CURRENT_BINARY_DIR}/generated/AppConstantsResource.h" @ONLY)

set(APP_CREDITS_PATH "${CMAKE_CURRENT_LIST_DIR}/../../../resources/credits.json")
set(APP_ISSUE_PATH "${CMAKE_CURRENT_LIST_DIR}/../../../resources/issue.txt")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${APP_CREDITS_PATH}" "${APP_ISSUE_PATH}")
file(READ "${APP_CREDITS_PATH}" APP_CREDITS_JSON)
file(READ "${APP_ISSUE_PATH}" APP_ISSUE_TEMPLATE)
configure_file("${CMAKE_CURRENT_LIST_DIR}/../src/context/SettingsResources.h.in"
    "${CMAKE_CURRENT_BINARY_DIR}/generated/SettingsResources.h" @ONLY)

add_library(passepartout-core STATIC ${CORE_SOURCES})
# Model headers pull in the JSON implementation throughout the core.
target_precompile_headers(passepartout-core PRIVATE <partout/shared/Json.h>)
target_link_libraries(passepartout-core
    PUBLIC passepartout-identity passepartout-models Threads::Threads
    PRIVATE Partout::Headers)
if(WIN32)
    set(windows_dir "${CMAKE_CURRENT_LIST_DIR}/../../src/windows")
    target_sources(passepartout-core PRIVATE
        "${windows_dir}/frontend/VpnProfiles.cc"
        "${windows_dir}/shared/Apartment.cc"
        "${windows_dir}/shared/ProfileConfiguration.cc")
    target_include_directories(passepartout-core PRIVATE "${windows_dir}")
    target_link_libraries(passepartout-core PRIVATE ole32 Partout::Platform)
endif()
target_include_directories(passepartout-core PUBLIC "${CMAKE_CURRENT_LIST_DIR}/../src"
    "${CMAKE_CURRENT_BINARY_DIR}/generated")

if(MSVC)
    windows_configure_msvc_cpp(passepartout-core)
else()
    target_compile_options(passepartout-core PRIVATE -Wall -Wextra -Wpedantic)
endif()
