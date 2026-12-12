cmake_minimum_required(VERSION 3.20)
project(idx_lst LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(idx_lib STATIC
        lib/include/List.h
        lib/include/Index.h
        lib/include/SearchResult.h
        lib/src/List.cpp
        lib/src/Index.cpp)

target_include_directories(idx_lib PUBLIC lib/include)

add_executable(list_builder list_builder.cpp)
target_link_libraries(list_builder PRIVATE idx_lib)

add_executable(index_builder index_builder.cpp)
target_link_libraries(index_builder PRIVATE idx_lib)

add_executable(deduplicate_list deduplicate_list.cpp)
target_link_libraries(deduplicate_list PRIVATE idx_lib)

add_executable(index_search index_search.cpp)
target_link_libraries(index_search PRIVATE idx_lib)
