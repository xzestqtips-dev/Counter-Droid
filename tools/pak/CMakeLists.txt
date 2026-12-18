cmake_minimum_required(VERSION 3.16)
project(pakpack LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# Standalone (CI builds just this to pack the maps for the Android APK) or added from the main CMakeLists.
include(${CMAKE_CURRENT_LIST_DIR}/../../cmake/zstd.cmake)
add_executable(pakpack pakpack.cpp)
target_link_libraries(pakpack PRIVATE libzstd_static)
