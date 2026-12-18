add_library(interpreter STATIC
    include/cad/geometry_api.h
    include/cad/blocks.h
    include/cad/obj.h
    include/cad/mesh_ops.h
    include/cad/selection.h
    include/cad/animation.h
    include/cad/skin.h
    include/cad/stage.h
    src/shapes.h
    src/shapes.cpp
    src/mesh_ops.cpp
    src/merge.cpp
    src/selection.cpp
    src/blocks.cpp
    src/modifiers.cpp
    src/build.cpp
    src/obj.cpp
    src/animation.cpp
    src/skin.cpp
    src/stage.cpp
)
add_library(cad::interpreter ALIAS interpreter)

target_include_directories(interpreter PUBLIC include)
target_compile_features(interpreter PUBLIC cxx_std_20)
target_link_libraries(interpreter PRIVATE cad-warnings)

add_executable(interpreter-test tests/interpreter-test.cpp)
target_link_libraries(interpreter-test PRIVATE interpreter cad-warnings)
add_test(NAME interpreter-test COMMAND interpreter-test)

add_executable(merge-test tests/merge-test.cpp)
target_link_libraries(merge-test PRIVATE interpreter cad-warnings)
add_test(NAME merge-test COMMAND merge-test)

add_executable(animation-test tests/animation-test.cpp)
target_link_libraries(animation-test PRIVATE interpreter cad-warnings)
add_test(NAME animation-test COMMAND animation-test)

add_executable(skin-test tests/skin-test.cpp)
target_link_libraries(skin-test PRIVATE interpreter cad-warnings)
add_test(NAME skin-test COMMAND skin-test)

add_executable(stage-test tests/stage-test.cpp)
target_link_libraries(stage-test PRIVATE interpreter cad-warnings)
add_test(NAME stage-test COMMAND stage-test)
