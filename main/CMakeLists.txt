find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets OpenGL OpenGLWidgets)

set(CMAKE_AUTOMOC ON)

add_library(cad-app STATIC
    include/app/AnimationView.h
    include/app/SceneView.h
    include/app/TimelineBar.h
    include/app/Camera.h
    include/app/DebugBar.h
    include/app/ProjectController.h
    include/app/ProjectFile.h
    include/app/BlockCard.h
    include/app/Evaluator.h
    include/app/FontSettings.h
    include/app/GeometryView.h
    include/app/HistorySettings.h
    include/app/Language.h
    include/app/LibraryStore.h
    include/app/LoadingSession.h
    include/app/MainSession.h
    include/app/SettingsSession.h
    include/app/Viewport.h
    include/app/Picking.h
    src/AnimationView.cpp
    src/SceneView.cpp
    src/TimelineBar.cpp
    src/Camera.cpp
    src/DebugBar.cpp
    src/ProjectController.cpp
    src/ProjectFile.cpp
    src/BlockCard.cpp
    src/Evaluator.cpp
    src/FontSettings.cpp
    src/GeometryView.cpp
    src/HistorySettings.cpp
    src/Language.cpp
    src/LibraryStore.cpp
    src/LoadingSession.cpp
    src/MainSession.cpp
    src/SettingsSession.cpp
    src/Viewport.cpp
    src/Picking.cpp
)
target_include_directories(cad-app PUBLIC include)
target_link_libraries(cad-app
    PUBLIC ui::framework cad::interpreter lang::library Qt6::Widgets Qt6::OpenGL Qt6::OpenGLWidgets
    PRIVATE cad-warnings)

add_executable(cad3d src/main.cpp)
target_link_libraries(cad3d PRIVATE cad-app cad-warnings)
add_custom_command(TARGET cad3d POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${LANGUAGE_DATA_DIR} $<TARGET_FILE_DIR:cad3d>/lang)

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

add_executable(font-settings-test tests/font-settings-test.cpp)
target_link_libraries(font-settings-test PRIVATE cad-app cad-warnings)

add_executable(picking-test tests/picking-test.cpp)
target_link_libraries(picking-test PRIVATE cad-app cad-warnings)

add_executable(animation-view-test tests/animation-view-test.cpp)
target_link_libraries(animation-view-test PRIVATE cad-app cad-warnings)

add_executable(scene-test tests/scene-test.cpp)
target_link_libraries(scene-test PRIVATE cad-app cad-warnings)

add_executable(language-app-test tests/language-app-test.cpp)
target_link_libraries(language-app-test PRIVATE cad-app cad-warnings)

add_test(NAME test-ui-grab
    COMMAND test-ui --grab ${CMAKE_CURRENT_BINARY_DIR}/shots)
add_test(NAME camera-test COMMAND camera-test)
add_test(NAME session-test COMMAND session-test)
add_test(NAME evaluator-test COMMAND evaluator-test)
add_test(NAME geometry-view-test COMMAND geometry-view-test)
add_test(NAME debug-bar-test COMMAND debug-bar-test)
add_test(NAME project-test COMMAND project-test)
add_test(NAME main-session-test COMMAND main-session-test)
add_test(NAME language-app-test COMMAND language-app-test)
add_test(NAME font-settings-test COMMAND font-settings-test)
add_test(NAME picking-test COMMAND picking-test)
add_test(NAME animation-view-test COMMAND animation-view-test)
add_test(NAME scene-test COMMAND scene-test)
set_tests_properties(test-ui-grab camera-test session-test evaluator-test geometry-view-test debug-bar-test project-test main-session-test language-app-test font-settings-test picking-test animation-view-test scene-test PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;CAD3D_LANG_DIR=${LANGUAGE_DATA_DIR};XDG_CONFIG_HOME=${CMAKE_CURRENT_BINARY_DIR}/testconfig")
