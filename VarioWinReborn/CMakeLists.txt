# VarioWinReborn/CMakeLists.txt
cmake_minimum_required(VERSION 3.24)
project(VarioWinReborn
    VERSION 0.1.0
    DESCRIPTION "Modern reimplementation of VARIOWIN (Pannatier, 1996)"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)

find_package(Qt6 REQUIRED COMPONENTS Core Widgets Test)
find_package(GEOS REQUIRED)
find_package(GDAL REQUIRED)

add_subdirectory(src/core)
add_subdirectory(src/io)
add_subdirectory(src/gui)

option(BUILD_TESTS "Build unit tests" ON)
if(BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
