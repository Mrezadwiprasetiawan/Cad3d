cmake_minimum_required(VERSION 3.21)
project(Cad3D VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "Build type" FORCE)
endif()

add_library(cad-warnings INTERFACE)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(cad-warnings INTERFACE -Wall -Wextra -Wpedantic)
endif()

enable_testing()

add_subdirectory(AI-memory)
add_subdirectory(UI-framework)
add_subdirectory(Interpreter)
add_subdirectory(Language)
add_subdirectory(main)
