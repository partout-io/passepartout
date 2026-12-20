include_guard(GLOBAL)
include("${CMAKE_CURRENT_LIST_DIR}/files.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/models.cmake")

set(APP_CONSTANTS_PATH "${CMAKE_CURRENT_LIST_DIR}/../resources/constants.json")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${APP_CONSTANTS_PATH}")
file(READ "${APP_CONSTANTS_PATH}" APP_CONSTANTS_JSON)
configure_file("${CMAKE_CURRENT_LIST_DIR}/shared/context/AppConstantsResource.h.in"
    "${CMAKE_CURRENT_BINARY_DIR}/generated/AppConstantsResource.h" @ONLY)

add_library(passepartout-shared STATIC ${SHARED_SOURCES})
target_include_directories(passepartout-shared PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_link_libraries(passepartout-shared
    PUBLIC passepartout-identity passepartout-models
    PRIVATE Partout::Headers)
if(WIN32)
    target_link_libraries(passepartout-shared PRIVATE windowsapp runtimeobject)
endif()
if(MSVC)
    # Let the AppContainer linker discard desktop-only functions such as atomic writes.
    target_compile_options(passepartout-shared PRIVATE /Gy /EHsc /permissive- /utf-8 /W4)
else()
    target_compile_options(passepartout-shared PRIVATE -Wall -Wextra -Wpedantic)
endif()
