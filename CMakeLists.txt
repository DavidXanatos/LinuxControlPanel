cmake_minimum_required(VERSION 3.21)

project(LinuxControlPanel
    VERSION 1.0.0
    DESCRIPTION "A classic Windows inspired Control Panel for Linux"
    LANGUAGES CXX)

#
# Umbrella build for the suite. Each component under here also configures on its
# own (cmake -S DeviceManager -B build); this file exists so that one build
# produces one Bin/linux-<arch> directory with a single shared copy of the
# bundled Qt, which is what ships.
#

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

set(LCP_TOP_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}"
    CACHE INTERNAL "Root of the suite, for Installer/ and Bin/ paths")

option(LCP_BUNDLE_QT
    "Copy Qt and the other runtime libraries that cannot be relied upon into Bin/, \
producing a build that runs on any reasonably current distribution" ON)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(PortableLinux)

lcp_autodetect_qt()

find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets Concurrent Network)
qt_standard_project_setup()

lcp_setup_output_and_rpath()

add_subdirectory(Common)
add_subdirectory(DeviceManager)
add_subdirectory(EventViewer)
add_subdirectory(ServiceManager)
add_subdirectory(UserManager)
add_subdirectory(TaskScheduler)
add_subdirectory(NetworkSettings)
add_subdirectory(ConfigEdit)
add_subdirectory(Router)
add_subdirectory(ControlPanel)

message(STATUS "LinuxControlPanel: output -> ${LCP_OUTPUT_DIR} (bundle Qt: ${LCP_BUNDLE_QT})")
