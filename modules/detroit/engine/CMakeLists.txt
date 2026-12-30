cmake_minimum_required(VERSION 3.20)
project(DetroitEnhanced VERSION 0.3.0 LANGUAGES CXX ASM_MASM)

if(NOT WIN32)
  message(FATAL_ERROR "Detroit: Become Human Enhanced targets Windows x64 only.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Generated export/stub/table files (tools/generate_proxy.py). Regenerate only
# when the proxy generator or the import list changes.
set(GENERATED
  "${CMAKE_CURRENT_SOURCE_DIR}/src/proxy_real.inc"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/proxy_table.inc"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/proxy_exports.def"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/proxy_stubs.asm")

add_library(vulkan1 SHARED
  src/config.cpp
  src/fov.cpp
  src/hud_fix.cpp
  src/log.cpp
  src/mod.cpp
  src/proxy.cpp
  src/ultrawide.cpp
  src/util.cpp
  src/proxy_stubs.asm
  src/proxy_exports.def
  ${GENERATED}
)

set_target_properties(vulkan1 PROPERTIES
  OUTPUT_NAME "vulkan-1"
  PREFIX ""
  SUFFIX ".dll"
)

target_include_directories(vulkan1 PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/../../../native"
  "${CMAKE_CURRENT_SOURCE_DIR}/src"
  "${CMAKE_CURRENT_SOURCE_DIR}/third_party/vulkan/include"
)

target_compile_definitions(vulkan1 PRIVATE
  WIN32_LEAN_AND_MEAN
  NOMINMAX
  _CRT_SECURE_NO_WARNINGS
  UNICODE
  _UNICODE
)

target_compile_options(vulkan1 PRIVATE
  /W4
  /permissive-
  /utf-8
  /EHsc
  $<$<CONFIG:Release>:/O2>
)

target_link_options(vulkan1 PRIVATE
  $<$<CONFIG:Release>:/DEBUG:NONE>
)

# The .def file lists the 128 exports. MASM stubs are linked in the same DLL.
set_target_properties(vulkan1 PROPERTIES LINK_FLAGS "/DEF:${CMAKE_CURRENT_SOURCE_DIR}/src/proxy_exports.def")

# Ninja/Make generators can use MASM when the ASM_MASM compiler is found.
enable_language(ASM_MASM)
