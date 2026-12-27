cmake_minimum_required(VERSION 3.20)
project(eye LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

add_executable(eye main.cpp)
target_link_options(eye PRIVATE -static)
target_link_libraries(eye PRIVATE gdi32)
