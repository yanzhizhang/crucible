# mock_host: a lightweight host for chrono strategy plugins (run_s) in research backtests. Linux, C++17 (gcc 11 baseline).
# The plugin source and the plugin contract stay in sht-demo and are compiled unchanged from there (read-only).
cmake_minimum_required(VERSION 3.16)
project(mock_host CXX)

set(SHT_DEMO "${CMAKE_CURRENT_SOURCE_DIR}/../../../../sht-demo" CACHE PATH "sht-demo checkout (read-only)")
get_filename_component(SHT_DEMO "${SHT_DEMO}" ABSOLUTE)
set(CHRONO_INC "${SHT_DEMO}/chrono/cpp")                          # <chrono/strat/strategy.hpp>
set(JSON5_INC "${SHT_DEMO}/chrono/cpp/third_party/json5pp")       # json5pp.hpp (run_s only)
set(DOCTEST_INC "${SHT_DEMO}/chrono/cpp/third_party")             # <doctest/doctest.h>
set(RUN_S_DIR "${SHT_DEMO}/chrono/cpp/strategy_plugins/run_s")
foreach(p "${CHRONO_INC}/chrono/strat/strategy.hpp" "${JSON5_INC}/json5pp.hpp" "${RUN_S_DIR}/run_s.cpp")
  if(NOT EXISTS "${p}")
    message(FATAL_ERROR "missing ${p}: set -DSHT_DEMO=<sht-demo checkout>")
  endif()
endforeach()

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# the plugin, built as sht-demo's strategy_plugins/CMakeLists.txt builds it
add_library(run_s SHARED "${RUN_S_DIR}/run_s.cpp")
set_target_properties(run_s PROPERTIES PREFIX "")
target_include_directories(run_s SYSTEM PRIVATE "${CHRONO_INC}" "${JSON5_INC}")
target_compile_options(run_s PRIVATE -Wall -Wextra -O3 -fPIC -fvisibility=hidden)

add_library(mock_host_core STATIC md.cpp host.cpp)
target_include_directories(mock_host_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_include_directories(mock_host_core SYSTEM PUBLIC "${CHRONO_INC}")
target_compile_options(mock_host_core PRIVATE -Wall -Wextra)
target_link_libraries(mock_host_core PUBLIC ${CMAKE_DL_LIBS})

add_executable(mock_host main.cpp)
target_link_libraries(mock_host PRIVATE mock_host_core)
target_compile_options(mock_host PRIVATE -Wall -Wextra)

add_executable(mock_host_tests tests.cpp)
target_link_libraries(mock_host_tests PRIVATE mock_host_core)
target_include_directories(mock_host_tests SYSTEM PRIVATE "${DOCTEST_INC}")
target_compile_options(mock_host_tests PRIVATE -Wall -Wextra)
target_compile_definitions(mock_host_tests PRIVATE "RUN_S_SO=\"$<TARGET_FILE:run_s>\"" "RUN_S_DIR=\"${RUN_S_DIR}\"")
add_dependencies(mock_host_tests run_s)
