add_library(language STATIC
    include/lang/catalog.h
    include/lang/registry.h
    include/lang/translator.h
    src/catalog.cpp
    src/registry.cpp
    src/translator.cpp
)
add_library(lang::library ALIAS language)

target_include_directories(language PUBLIC include)
target_compile_features(language PUBLIC cxx_std_20)
target_link_libraries(language PRIVATE cad-warnings)

set(LANGUAGE_DATA_DIR ${CMAKE_CURRENT_SOURCE_DIR}/data CACHE INTERNAL "")

add_executable(language-test tests/language-test.cpp)
target_link_libraries(language-test PRIVATE language cad-warnings)
target_compile_definitions(language-test PRIVATE LANGUAGE_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
add_test(NAME language-test COMMAND language-test)
