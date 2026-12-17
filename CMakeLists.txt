cmake_minimum_required(VERSION 3.25)
project(liblochistory LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)

set(CMAKE_MODULE_PATH ${CMAKE_MODULE_PATH} "${CMAKE_SOURCE_DIR}/cmake")
find_package(git2 REQUIRED)
include_directories(${GIT2_INCLUDE_DIR})

add_library(lochistory STATIC
    src/lochistory.hpp
    src/lochistory.cpp
)

target_link_libraries(
    lochistory PRIVATE ${GIT2_LIBRARIES}
)
