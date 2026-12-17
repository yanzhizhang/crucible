cmake_minimum_required(VERSION 3.16)
project(pmhost CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
# PM's libs are dlopen'd from the exec copy at run time (LD_LIBRARY_PATH=./lib); nothing vendor is linked here
add_executable(pmhost pmhost.cpp)
target_link_libraries(pmhost PRIVATE dl pthread)
# export ONLY pmhost's pthread_setaffinity_np / sched_setaffinity / pthread_create / __cxa_throw / std::__throw_out_of_range, so they
# interpose PM's calls (--cpu-base, --trace-threads, --trace-throw) and nothing
# else of pmhost (e.g. the weak vtable of its qtapi::IStockMD declaration) can interpose libqtapi's own symbols
target_link_options(pmhost PRIVATE "-Wl,--dynamic-list=${CMAKE_CURRENT_SOURCE_DIR}/exports.list")
