cmake_minimum_required(VERSION 3.15)
project(SnowMaskExtension LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(SnowMaskExtension SHARED src/main.cpp)

target_compile_definitions(SnowMaskExtension PRIVATE
    _CRT_SECURE_NO_WARNINGS
    WIN32_LEAN_AND_MEAN
)

target_compile_definitions(SnowMaskExtension PRIVATE
    UNICODE
    _UNICODE
)

set_target_properties(SnowMaskExtension PROPERTIES
    OUTPUT_NAME "SnowMaskExtension"
    PREFIX ""
    SUFFIX ".dll"
)

if(MSVC)
    target_compile_options(SnowMaskExtension PRIVATE /O2 /DNDEBUG)
endif()