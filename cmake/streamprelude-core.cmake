# StreamPrelude core library (pure C++20; shared by the plugin and the tests).
include_guard(GLOBAL)

set(_sp_root "${CMAKE_CURRENT_LIST_DIR}/..")

add_library(streamprelude-core STATIC)
target_compile_features(streamprelude-core PUBLIC cxx_std_20)
set_target_properties(
  streamprelude-core
  PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON POSITION_INDEPENDENT_CODE ON
)
target_include_directories(streamprelude-core PUBLIC "${_sp_root}/src" "${_sp_root}/third_party")
target_sources(
  streamprelude-core
  PRIVATE
    "${_sp_root}/src/core/state_machine.cpp"
    "${_sp_root}/src/core/intro_controller.cpp"
    "${_sp_root}/src/core/countdown_format.cpp"
    "${_sp_root}/src/core/presentation.cpp"
    "${_sp_root}/src/media/playback_plan.cpp"
    "${_sp_root}/src/transitions/curves.cpp"
    "${_sp_root}/src/profiles/profile_store.cpp"
    "${_sp_root}/src/websocket/remote_commands.cpp"
  PUBLIC
    "${_sp_root}/src/core/settings.hpp"
    "${_sp_root}/src/core/state_machine.hpp"
    "${_sp_root}/src/core/intro_controller.hpp"
    "${_sp_root}/src/core/countdown_format.hpp"
    "${_sp_root}/src/core/presentation.hpp"
    "${_sp_root}/src/core/trigger_guard.hpp"
    "${_sp_root}/src/media/playback_plan.hpp"
    "${_sp_root}/src/timing/clock.hpp"
    "${_sp_root}/src/transitions/curves.hpp"
    "${_sp_root}/src/profiles/profile_store.hpp"
    "${_sp_root}/src/websocket/remote_commands.hpp"
)
if(MSVC)
  target_compile_options(streamprelude-core PRIVATE /utf-8 /W4 /permissive-)
else()
  target_compile_options(streamprelude-core PRIVATE -Wall -Wextra)
endif()
find_package(Threads REQUIRED)
target_link_libraries(streamprelude-core PUBLIC Threads::Threads)
