include_guard(GLOBAL)
include("${CMAKE_CURRENT_LIST_DIR}/files.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/models.cmake")

add_library(passepartout-shared STATIC ${SHARED_SOURCES})
target_link_libraries(passepartout-shared
    PUBLIC passepartout-identity passepartout-models
    PRIVATE Partout::Headers)
if(MSVC)
    # Let the AppContainer linker discard desktop-only functions such as atomic writes.
    target_compile_options(passepartout-shared PRIVATE /Gy /EHsc /permissive- /utf-8 /W4)
else()
    target_compile_options(passepartout-shared PRIVATE -Wall -Wextra -Wpedantic)
endif()
