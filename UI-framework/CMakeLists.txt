find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets)

set(CMAKE_AUTOMOC ON)

add_library(ui-framework STATIC
    include/ui/Theme.h
    include/ui/FontStyle.h
    include/ui/ProgressIndicator.h
    include/ui/View.h
    include/ui/NumberField.h
    include/ui/ChoiceField.h
    include/ui/TabMenuBar.h
    include/ui/ModeTabBar.h
    include/ui/Splitter.h
    include/ui/Session.h
    include/ui/SessionHost.h
    src/Theme.cpp
    src/FontStyle.cpp
    src/ProgressIndicator.cpp
    src/View.cpp
    src/NumberField.cpp
    src/ChoiceField.cpp
    src/TabMenuBar.cpp
    src/ModeTabBar.cpp
    src/Splitter.cpp
    src/Session.cpp
    src/SessionHost.cpp
)
add_library(ui::framework ALIAS ui-framework)

target_include_directories(ui-framework PUBLIC include)
target_link_libraries(ui-framework PUBLIC Qt6::Widgets PRIVATE cad-warnings)

add_executable(ui-widgets-test tests/widgets-test.cpp)
target_link_libraries(ui-widgets-test PRIVATE ui::framework cad-warnings)
add_test(NAME ui-widgets-test COMMAND ui-widgets-test)
set_tests_properties(ui-widgets-test PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)
