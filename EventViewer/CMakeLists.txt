cmake_minimum_required(VERSION 3.21)

project(EventViewer
    VERSION 1.0.0
    DESCRIPTION "Windows-style Event Viewer for Linux"
    LANGUAGES CXX)

#
# Builds either on its own (cmake -S EventViewer -B build) or as part of the
# LinuxControlPanel suite. Standalone, it has to do the setup the umbrella
# CMakeLists would otherwise have done.
#
if(PROJECT_IS_TOP_LEVEL)
    set(CMAKE_CXX_STANDARD 17)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    set(CMAKE_CXX_EXTENSIONS OFF)

    if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
        set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
    endif()

    # Bin/ and Installer/ live one level up, in the suite root.
    get_filename_component(_suite_root "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
    set(LCP_TOP_SOURCE_DIR "${_suite_root}" CACHE INTERNAL "Root of the suite")

    option(LCP_BUNDLE_QT
        "Copy Qt and the other runtime libraries that cannot be relied upon into \
Bin/, producing a build that runs on any reasonably current distribution" ON)

    list(APPEND CMAKE_MODULE_PATH "${LCP_TOP_SOURCE_DIR}/cmake")
    include(PortableLinux)

    lcp_autodetect_qt()

    find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets Concurrent)
    qt_standard_project_setup()

    lcp_setup_output_and_rpath()
endif()

qt_add_executable(eventviewer
    src/main.cpp

    src/core/JournalEntry.h             src/core/JournalEntry.cpp
    src/core/JournalQuery.h             src/core/JournalQuery.cpp
    src/core/Journal.h                  src/core/Journal.cpp
    src/core/LogFiles.h                 src/core/LogFiles.cpp

    src/model/EventModel.h              src/model/EventModel.cpp

    src/ui/DetailsPane.h                src/ui/DetailsPane.cpp
    src/ui/FilterDialog.h               src/ui/FilterDialog.cpp
    src/ui/MainWindow.h                 src/ui/MainWindow.cpp
)

target_include_directories(eventviewer PRIVATE src)

target_link_libraries(eventviewer PRIVATE Qt6::Widgets Qt6::Concurrent)
lcp_use_common(eventviewer)

target_compile_options(eventviewer PRIVATE
    -Wall -Wextra -Wpedantic -Wno-unused-parameter)

set_target_properties(eventviewer PROPERTIES
    WIN32_EXECUTABLE OFF
    MACOSX_BUNDLE OFF)

# Copies Qt next to the executable; a no-op when LCP_BUNDLE_QT is off.
lcp_bundle_qt(eventviewer)

install(TARGETS eventviewer RUNTIME DESTINATION bin)
install(FILES eventviewer.desktop DESTINATION share/applications)
