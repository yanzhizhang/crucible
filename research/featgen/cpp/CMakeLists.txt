# The whole-book replay behind book_day.py (bookgen). Needs only a C++20 compiler (book_day.py also builds it with one
# g++ command when cmake is absent):
#       cmake -S research/featgen/cpp -B research/featgen/cpp/build -G Ninja && cmake --build research/featgen/cpp/build
cmake_minimum_required(VERSION 3.24)
project(crucible_featgen CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
# -O2 and no fast-math / FMA contraction: the program must give the same doubles as the Python definitions
set(CMAKE_CXX_FLAGS_RELEASE "-O2 -DNDEBUG -ffp-contract=off")
find_package(Threads REQUIRED)
add_executable(bookgen bookgen.cpp)
target_link_libraries(bookgen PRIVATE Threads::Threads)
