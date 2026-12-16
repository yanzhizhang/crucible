cmake_minimum_required(VERSION 3.16)
project(crucible_engine CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
# -O2 and no -ffast-math: the C++ engine must reproduce the Python engine bit for bit (same IEEE operations, same order).
set(CMAKE_CXX_FLAGS_RELEASE "-O2 -DNDEBUG -ffp-contract=off")
# CRUCIBLE_NATIVE=ON adds -march=native: this host's full instruction set (AVX2 / AVX-512). Off by default: the default
# build runs on any x86-64 box. -ffp-contract=off still forbids fused multiply-adds, so results should not move, but a
# native build is used only after golden_check passes on it, and is built on each host itself (never copied across).
option(CRUCIBLE_NATIVE "build for this host's CPU (-march=native)" OFF)
if(CRUCIBLE_NATIVE)
  string(APPEND CMAKE_CXX_FLAGS_RELEASE " -march=native")
endif()
add_executable(engine main.cpp)
add_executable(ring_export ring_export.cpp)  # the MDGateway shm rings -> events.bin + levels.bin (run_cpp --rings)
find_package(Threads REQUIRED)
target_link_libraries(engine PRIVATE Threads::Threads)
# The same engine as a shared library with a C ABI (capi.cpp -> libengine.so), loaded by research/engine/pyengine.py.
add_library(engine_capi SHARED capi.cpp)
set_target_properties(engine_capi PROPERTIES OUTPUT_NAME engine POSITION_INDEPENDENT_CODE ON)
target_link_libraries(engine_capi PRIVATE Threads::Threads)
