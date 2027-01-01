cmake_minimum_required(VERSION 3.22)
project(sofia_core VERSION 0.1.0 LANGUAGES CXX)

add_library(sofia_core STATIC
    src/crypto.cpp
    src/vault.cpp
    src/router.cpp
    src/engine.cpp
)

target_include_directories(sofia_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_compile_features(sofia_core PUBLIC cxx_std_20)
target_compile_options(sofia_core PRIVATE
    -Wall -Wextra -Wpedantic
    -fno-exceptions
)

option(SOFIA_BUILD_TESTS "Build sofia-core unit tests" OFF)
if(SOFIA_BUILD_TESTS)
    enable_testing()
    add_executable(test_sofia_core tests/test_sofia_core.cpp)
    target_link_libraries(test_sofia_core PRIVATE sofia_core)
    target_compile_features(test_sofia_core PRIVATE cxx_std_20)
    add_test(NAME sofia_core_tests COMMAND test_sofia_core)
endif()

