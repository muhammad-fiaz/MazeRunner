# SPDX-License-Identifier: GPL-3.0-only
cmake_minimum_required(VERSION 3.25)
project(MazeRunner VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

configure_file(cmake/version.hpp.in
               ${CMAKE_CURRENT_BINARY_DIR}/generated/mazerunner/version.hpp @ONLY)

set(MAZERUNNER_SOURCES
    src/core/rng.cpp
    src/maze/maze.cpp
    src/maze/pathfinding.cpp
    src/ai/enemy.cpp
    src/game/game.cpp
    src/ui/renderer.cpp
    src/ui/app.cpp
    src/ui/app_draw.cpp
    src/platform/terminal.cpp
    src/storage/save.cpp
)

add_library(MazeRunnerLib STATIC ${MAZERUNNER_SOURCES})
target_include_directories(MazeRunnerLib PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_BINARY_DIR}/generated
)
target_compile_features(MazeRunnerLib PUBLIC cxx_std_23)

if(MSVC)
    target_compile_options(MazeRunnerLib PRIVATE /W4 /WX /permissive-)
elseif(CMAKE_CXX_COMPILER_ID MATCHES "Clang|AppleClang|GNU")
    target_compile_options(MazeRunnerLib PRIVATE -Wall -Wextra -Wpedantic -Werror -Wshadow)
endif()

add_executable(MazeRunner src/main.cpp)
target_link_libraries(MazeRunner PRIVATE MazeRunnerLib)
if(MSVC)
    target_compile_options(MazeRunner PRIVATE /W4 /WX /permissive-)
elseif(CMAKE_CXX_COMPILER_ID MATCHES "Clang|AppleClang|GNU")
    target_compile_options(MazeRunner PRIVATE -Wall -Wextra -Wpedantic -Werror -Wshadow)
endif()

if(MINGW)
    # Static release on MinGW avoids runtime DLL dependencies.
    target_link_options(MazeRunner PRIVATE $<$<CONFIG:Release>:-static -static-libgcc -static-libstdc++>)
endif()

include(CTest)
if(BUILD_TESTING)
    add_executable(MazeRunnerTests
        tests/test_main.cpp
        tests/test_maze.cpp
        tests/test_enemy.cpp
        tests/test_game.cpp
        tests/test_storage.cpp
    )
    target_include_directories(MazeRunnerTests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
    target_link_libraries(MazeRunnerTests PRIVATE MazeRunnerLib)
    if(MSVC)
        target_compile_options(MazeRunnerTests PRIVATE /W4 /WX /permissive-)
    elseif(CMAKE_CXX_COMPILER_ID MATCHES "Clang|AppleClang|GNU")
        target_compile_options(MazeRunnerTests PRIVATE -Wall -Wextra -Wpedantic -Werror -Wshadow)
    endif()
    add_test(NAME mazerunner_tests COMMAND MazeRunnerTests)
endif()
