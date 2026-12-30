# FC2 Night Vision - an FCSE plugin. See README.md.
cmake_minimum_required(VERSION 3.21)

# Static CRT (/MT), matching FCSE.exe; must be set before project() to take effect.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(NightVision CXX RC)

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
  message(FATAL_ERROR "NightVision must be built 32-bit (x86): Far Cry 2 is a 32-bit process.")
endif()

add_library(NightVision SHARED
  src/main.cpp
  src/controls.cpp
  src/crate.cpp
  src/pace.cpp
  src/pages.cpp
  src/detect.cpp
  src/gear.cpp
  src/goggles.cpp
  src/heat.cpp
  src/input.cpp
  src/scope.cpp
  src/scope_frame.cpp
  src/scope_model.cpp
  src/attachment.cpp
  src/arm.cpp
  src/worn.cpp
  src/screen.cpp
  src/sound.cpp
  src/sound_data.rc
)
target_include_directories(NightVision PRIVATE src external/fcse)
target_link_libraries(NightVision PRIVATE winmm)
set_target_properties(NightVision PROPERTIES OUTPUT_NAME "NightVision" PREFIX "" CXX_STANDARD 20)

if(MINGW)
  # No runtime DLLs to ship beside the plugin.
  target_link_options(NightVision PRIVATE -static -static-libgcc -static-libstdc++)
  # The game calls in with its stack aligned to only 4, and is handed buffers it needs aligned to 16.
  target_compile_options(NightVision PRIVATE -Wall -Wextra -mstackrealign)
endif()
