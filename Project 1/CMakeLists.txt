cmake_minimum_required(VERSION 3.15)
project(heapdb LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# All headers
include_directories(${CMAKE_SOURCE_DIR}/include)

# All sources
file(GLOB SRC_FILES src/*.cpp)

add_executable(heapdb ${SRC_FILES})
