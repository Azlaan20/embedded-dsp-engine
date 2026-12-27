cmake_minimum_required(VERSION 3.20)
project(embedded_dsp_engine CXX)

option(SANITIZE "Address and undefined behaviour checks" OFF)
option(COVERAGE "Coverage of the library" OFF)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
# Same results on every computer: no fused multiply-add
add_compile_options(-Wall -Wextra -Wpedantic -Wshadow -ffp-contract=off)
if(SANITIZE)
  add_compile_options(-fsanitize=address,undefined,float-cast-overflow -fno-sanitize-recover=all)
  add_link_options(-fsanitize=address,undefined,float-cast-overflow)
endif()
if(WIN32)
  add_link_options(-static)
endif()

file(GLOB SOURCES lib/edsp/src/*.cpp)
add_library(edsp STATIC ${SOURCES})
target_include_directories(edsp PUBLIC lib/edsp/src)
target_compile_options(edsp PRIVATE -Wconversion -Werror)
set_target_properties(edsp PROPERTIES CXX_STANDARD 11 CXX_STANDARD_REQUIRED ON)
if(COVERAGE)
  target_compile_options(edsp PRIVATE -O0 --coverage)
  target_link_options(edsp PUBLIC --coverage)
endif()

add_library(edsp_host SHARED host/dll.cpp)
target_link_libraries(edsp_host PRIVATE edsp)
target_compile_features(edsp_host PRIVATE cxx_std_14)

add_executable(target_on_host firmware/main.cpp)
target_link_libraries(target_on_host PRIVATE edsp)

enable_testing()
include(FetchContent)
FetchContent_Declare(doctest
  URL https://github.com/doctest/doctest/archive/refs/tags/v2.4.12.tar.gz
  URL_HASH SHA256=73381c7aa4dee704bd935609668cf41880ea7f19fa0504a200e13b74999c2d70
  SOURCE_SUBDIR none)
FetchContent_MakeAvailable(doctest)
add_executable(tests tests/test_design.cpp tests/test_filter.cpp tests/test_stream.cpp tests/test_spectrum.cpp)
target_include_directories(tests SYSTEM PRIVATE ${doctest_SOURCE_DIR}/doctest)
target_link_libraries(tests PRIVATE edsp)
target_compile_features(tests PRIVATE cxx_std_14)
add_test(NAME tests COMMAND tests)
