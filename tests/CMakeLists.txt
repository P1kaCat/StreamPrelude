# StreamPrelude unit tests. Can be configured standalone (no OBS SDK needed):
#   cmake -S tests -B build-tests && cmake --build build-tests && ctest --test-dir build-tests
cmake_minimum_required(VERSION 3.20)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  project(streamprelude-tests LANGUAGES CXX)
  enable_testing()
  include("${CMAKE_CURRENT_SOURCE_DIR}/../cmake/streamprelude-core.cmake")
endif()

option(STREAMPRELUDE_SANITIZE "Build tests with AddressSanitizer/UBSan (GCC/Clang)" OFF)

add_executable(
  streamprelude-tests
  test_main.cpp
  test_state_machine.cpp
  test_controller.cpp
  test_timing_media.cpp
  test_presentation.cpp
  test_profiles.cpp
  test_remote.cpp
)
target_link_libraries(streamprelude-tests PRIVATE streamprelude-core)
set_target_properties(streamprelude-tests PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON)
if(MSVC)
  target_compile_options(streamprelude-tests PRIVATE /utf-8)
endif()

if(STREAMPRELUDE_SANITIZE AND NOT MSVC)
  foreach(t streamprelude-tests streamprelude-core)
    target_compile_options(${t} PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(${t} PRIVATE -fsanitize=address,undefined)
  endforeach()
endif()

add_test(NAME streamprelude-unit COMMAND streamprelude-tests)
