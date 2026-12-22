# Portable application core, also used by the standalone tests.
include_guard(GLOBAL)
include("${CMAKE_CURRENT_LIST_DIR}/filenames.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/shared.cmake")

# Shared application state and persistence
find_package(Threads REQUIRED)

set(APP_CREDITS_PATH "${CMAKE_CURRENT_LIST_DIR}/../../resources/credits.json")
set(APP_ISSUE_PATH "${CMAKE_CURRENT_LIST_DIR}/../../resources/issue.txt")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${APP_CREDITS_PATH}" "${APP_ISSUE_PATH}")
file(READ "${APP_CREDITS_PATH}" APP_CREDITS_JSON)
file(READ "${APP_ISSUE_PATH}" APP_ISSUE_TEMPLATE)
configure_file("${CMAKE_CURRENT_LIST_DIR}/../src/app/context/SettingsResources.h.in"
    "${CMAKE_CURRENT_BINARY_DIR}/generated/SettingsResources.h" @ONLY)

add_library(passepartout-core STATIC ${CORE_SOURCES})
# Model headers pull in the JSON implementation throughout the core.
target_precompile_headers(passepartout-core PRIVATE <partout/Json.h>)
target_link_libraries(passepartout-core
    PUBLIC passepartout-shared Threads::Threads
    PRIVATE Partout::Headers)
if(WIN32)
    target_link_libraries(passepartout-core PRIVATE ole32)
endif()
target_include_directories(passepartout-core PUBLIC "${CMAKE_CURRENT_LIST_DIR}/../src/app"
    "${CMAKE_CURRENT_BINARY_DIR}/generated")

if(MSVC)
    target_compile_options(passepartout-core PRIVATE /EHsc /permissive- /utf-8 /W4)
else()
    target_compile_options(passepartout-core PRIVATE -Wall -Wextra -Wpedantic)
endif()
