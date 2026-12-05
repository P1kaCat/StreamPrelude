cmake_minimum_required(VERSION 3.28...3.30)

# Warnings are reported but do not fail the build by default (also in the CI
# presets). Pass -DCMAKE_COMPILE_WARNING_AS_ERROR=ON to make them fatal.
if(NOT DEFINED CMAKE_COMPILE_WARNING_AS_ERROR)
  set(CMAKE_COMPILE_WARNING_AS_ERROR OFF)
endif()

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/common/bootstrap.cmake" NO_POLICY_SCOPE)

project(${_name} VERSION ${_version})

option(ENABLE_FRONTEND_API "Use obs-frontend-api for UI functionality" ON)
option(ENABLE_QT "Use Qt functionality" ON)
option(STREAMPRELUDE_BUILD_TESTS "Build the StreamPrelude unit tests" OFF)

include(compilerconfig)
include(defaults)
include(helpers)

# ---------------------------------------------------------------------------
# Core library: pure C++20, no OBS / Qt dependency (unit-tested on its own).
# ---------------------------------------------------------------------------
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/streamprelude-core.cmake")

# ---------------------------------------------------------------------------
# OBS plugin module
# ---------------------------------------------------------------------------
add_library(${CMAKE_PROJECT_NAME} MODULE)
target_compile_features(${CMAKE_PROJECT_NAME} PRIVATE cxx_std_20)
set_target_properties(${CMAKE_PROJECT_NAME} PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON)

find_package(libobs REQUIRED)
target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE OBS::libobs streamprelude-core)

if(NOT ENABLE_FRONTEND_API OR NOT ENABLE_QT)
  message(FATAL_ERROR "StreamPrelude requires ENABLE_FRONTEND_API and ENABLE_QT (dock and scene control).")
endif()

find_package(obs-frontend-api REQUIRED)
target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE OBS::obs-frontend-api)

find_package(Qt6 REQUIRED COMPONENTS Widgets Core)
target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE Qt6::Core Qt6::Widgets)
target_compile_options(
  ${CMAKE_PROJECT_NAME}
  PRIVATE $<$<C_COMPILER_ID:Clang,AppleClang>:-Wno-quoted-include-in-framework-header -Wno-comma>
)
set_target_properties(${CMAKE_PROJECT_NAME} PROPERTIES AUTOMOC ON AUTOUIC ON AUTORCC ON)

target_include_directories(
  ${CMAKE_PROJECT_NAME}
  PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src" "${CMAKE_CURRENT_SOURCE_DIR}/third_party/obs-websocket"
)

target_sources(
  ${CMAKE_PROJECT_NAME}
  PRIVATE
    src/obs/plugin_main.cpp
    src/obs/plugin_context.cpp
    src/obs/plugin_context.hpp
    src/obs/intro_source.cpp
    src/obs/intro_source.hpp
    src/obs/frontend_bridge.cpp
    src/obs/frontend_bridge.hpp
    src/obs/hotkeys.cpp
    src/obs/hotkeys.hpp
    src/media/media_layer.cpp
    src/media/media_layer.hpp
    src/rendering/compositor.cpp
    src/rendering/compositor.hpp
    src/rendering/text_layer.cpp
    src/rendering/text_layer.hpp
    src/websocket/remote_api.cpp
    src/websocket/remote_api.hpp
    src/ui/prelude_dock.cpp
    src/ui/prelude_dock.hpp
    src/ui/color_button.cpp
    src/ui/color_button.hpp
)

set_target_properties_plugin(${CMAKE_PROJECT_NAME} PROPERTIES OUTPUT_NAME ${_name})

if(STREAMPRELUDE_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests "${CMAKE_BINARY_DIR}/tests")
endif()
