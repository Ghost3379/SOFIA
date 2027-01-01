cmake_minimum_required(VERSION 3.22.1)
project(sofia_jni LANGUAGES CXX)

# Pull in the portable C++20 sofia-core library from repository root
add_subdirectory(
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../../../sofia-core
    ${CMAKE_CURRENT_BINARY_DIR}/sofia-core-build
)

add_library(sofia_jni SHARED
    sofia_jni.cpp
)

target_link_libraries(sofia_jni PRIVATE
    sofia_core
    log
)

target_compile_features(sofia_jni PRIVATE cxx_std_20)
target_compile_options(sofia_jni PRIVATE -Wall -Wextra -fno-exceptions)
# 16KB page-size alignment for modern Android 15/16 devices (e.g., Galaxy Z Flip 7)
target_link_options(sofia_jni PRIVATE "-Wl,-z,max-page-size=16384")

