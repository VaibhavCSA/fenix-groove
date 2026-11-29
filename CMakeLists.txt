cmake_minimum_required(VERSION 3.22)
project(FenixGroove VERSION 0.4.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(FENIX_BUILD_PLUGIN "Build the JUCE plugin (VST3 / AU / Standalone)" ON)

enable_testing()
add_subdirectory(core)

if(FENIX_BUILD_PLUGIN)
    add_subdirectory(plugin)
endif()
