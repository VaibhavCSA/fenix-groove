cmake_minimum_required(VERSION 3.22)
project(FenixGrooveCore VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(FENIX_BUILD_TESTS "Build unit tests" ON)
option(FENIX_BUILD_CLI "Build the fenix_groove command-line tool" ON)

# Core engine: no JUCE, no third-party deps. The JUCE plugin links this target.
add_library(fenix_groove_core STATIC
    src/Theory.cpp
    src/Genre.cpp
    src/Generator.cpp
    src/MidiFile.cpp
    src/Analysis.cpp
    src/Editing.cpp
    src/StyleDNA.cpp
    src/PitchDetect.cpp)
target_include_directories(fenix_groove_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
# The plugin is a shared library, so the static core must be position-independent.
set_target_properties(fenix_groove_core PROPERTIES POSITION_INDEPENDENT_CODE ON)

if(MSVC)
    # /fp:precise is the default; never use /fp:fast here (it would break seed determinism).
    target_compile_options(fenix_groove_core PRIVATE /W4 /permissive- /fp:precise)
else()
    target_compile_options(fenix_groove_core PRIVATE -Wall -Wextra -Wpedantic -fno-fast-math)
endif()

if(FENIX_BUILD_CLI)
    add_executable(fenix_groove tools/groove_cli.cpp)
    target_link_libraries(fenix_groove PRIVATE fenix_groove_core)
endif()

if(FENIX_BUILD_TESTS)
    enable_testing()
    add_executable(fenix_groove_tests
        tests/test_main.cpp
        tests/test_theory.cpp
        tests/test_generator.cpp
        tests/test_scheduler.cpp
        tests/test_editing.cpp
        tests/test_style.cpp
        tests/test_pitch.cpp)
    target_link_libraries(fenix_groove_tests PRIVATE fenix_groove_core)
    add_test(NAME fenix_groove_tests COMMAND fenix_groove_tests)
endif()
