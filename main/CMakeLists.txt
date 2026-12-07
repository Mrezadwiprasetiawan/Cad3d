find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets OpenGL OpenGLWidgets)

set(CMAKE_AUTOMOC ON)

add_library(cad-app STATIC
    include/app/Camera.h
    include/app/DebugBar.h
    include/app/ProjectController.h
    include/app/ProjectFile.h
    include/app/BlockCard.h
    include/app/Evaluator.h
    include/app/GeometryView.h
    include/app/LoadingSession.h
    include/app/MainSession.h
    include/app/Viewport.h
    src/Camera.cpp
    src/DebugBar.cpp
    src/ProjectController.cpp
    src/ProjectFile.cpp
    src/BlockCard.cpp
    src/Evaluator.cpp
    src/GeometryView.cpp
    src/LoadingSession.cpp
    src/MainSession.cpp
    src/Viewport.cpp
)
target_include_directories(cad-app PUBLIC include)
target_link_libraries(cad-app
    PUBLIC ui::framework cad::interpreter Qt6::Widgets Qt6::OpenGL Qt6::OpenGLWidgets
    PRIVATE cad-warnings)

add_executable(cad3d src/main.cpp)
target_link_libraries(cad3d PRIVATE cad-app cad-warnings)

add_executable(test-ui test-ui.cpp)
target_link_libraries(test-ui PRIVATE ui::framework cad-warnings)

add_executable(camera-test tests/camera-test.cpp)
target_link_libraries(camera-test PRIVATE cad-app cad-warnings)

add_executable(session-test tests/session-test.cpp)
target_link_libraries(session-test PRIVATE cad-app cad-warnings)

add_executable(evaluator-test tests/evaluator-test.cpp)
target_link_libraries(evaluator-test PRIVATE cad-app cad-warnings)

add_executable(geometry-view-test tests/geometry-view-test.cpp)
target_link_libraries(geometry-view-test PRIVATE cad-app cad-warnings)

add_executable(project-test tests/project-test.cpp)
target_link_libraries(project-test PRIVATE cad-app cad-warnings)

add_executable(main-session-test tests/main-session-test.cpp)
target_link_libraries(main-session-test PRIVATE cad-app cad-warnings)

add_executable(debug-bar-test tests/debug-bar-test.cpp)
target_link_libraries(debug-bar-test PRIVATE cad-app cad-warnings)

add_test(NAME test-ui-grab
    COMMAND test-ui --grab ${CMAKE_CURRENT_BINARY_DIR}/shots)
add_test(NAME camera-test COMMAND camera-test)
add_test(NAME session-test COMMAND session-test)
add_test(NAME evaluator-test COMMAND evaluator-test)
add_test(NAME geometry-view-test COMMAND geometry-view-test)
add_test(NAME debug-bar-test COMMAND debug-bar-test)
add_test(NAME project-test COMMAND project-test)
add_test(NAME main-session-test COMMAND main-session-test)
set_tests_properties(test-ui-grab camera-test session-test evaluator-test geometry-view-test debug-bar-test project-test main-session-test PROPERTIES
    ENVIRONMENT QT_QPA_PLATFORM=offscreen)
