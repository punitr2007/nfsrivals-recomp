# nfs_rivals - ReXGlue Recompiled Project
#
# default.xex is the program. It loads race.splash, race.main and engine.buildinfo, which codegen makes into DLLs.

cmake_minimum_required(VERSION 3.25)
project(nfs_rivals LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(rexglue 0.15.0 REQUIRED CONFIG)
rexglue_project(nfs_rivals OUTPUT_DIR generated/default)

add_executable(nfs_rivals WIN32 src/main.cpp)
rexglue_setup_target(nfs_rivals)

# The hooks of nfs_rivals_manifest.toml are all in the engine.
target_sources(nfs_rivals_race_main PRIVATE src/race_hooks.cpp)
foreach (module nfs_rivals_recompiled nfs_rivals_race_splash nfs_rivals_race_main)
  target_precompile_headers(${module} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src/interrupt_lock.h")
endforeach ()
