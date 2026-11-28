#
# The generator of the built-in icons. Not part of the suite's build: the
# PNGs it draws are kept in Common/icons/linuxcp/50x50. To redraw them:
#
#   cmake -S Common/icons/generator -B build-icons -DCMAKE_PREFIX_PATH=<Qt>
#   cmake --build build-icons
#   build-icons/lcp-icongen Common/icons/linuxcp/50x50 --sheet /tmp/icons.png
#
cmake_minimum_required(VERSION 3.21)
project(lcp-icongen LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(Qt6 6.5 REQUIRED COMPONENTS Gui)

add_executable(lcp-icongen main.cpp Icons.h Icons.cpp Paint.h Paint.cpp)
target_link_libraries(lcp-icongen PRIVATE Qt6::Gui)
target_compile_options(lcp-icongen PRIVATE -Wall -Wextra -Wpedantic)
