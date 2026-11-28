cmake_minimum_required(VERSION 3.21)

project(ConfigEdit
    VERSION 1.0.0
    DESCRIPTION "A registry editor for Linux configuration files"
    LANGUAGES CXX)

#
# Builds either on its own (cmake -S ConfigEdit -B build) or as part of the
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

qt_add_executable(configedit
    src/main.cpp

    src/core/ConfigScan.h               src/core/ConfigScan.cpp
    src/core/ConfigFile.h               src/core/ConfigFile.cpp
    src/core/PackageDb.h                src/core/PackageDb.cpp

    src/ui/Highlighter.h                src/ui/Highlighter.cpp
    src/ui/CodeEditor.h                 src/ui/CodeEditor.cpp
    src/ui/FindBar.h                    src/ui/FindBar.cpp
    src/ui/MainWindow.h                 src/ui/MainWindow.cpp
)

# The icon, inside the program (:/icons/configedit.svg) and installed for the menu.
qt_add_resources(configedit "icons"
    PREFIX "/"
    FILES icons/configedit.svg)

target_include_directories(configedit PRIVATE src)

target_link_libraries(configedit PRIVATE Qt6::Widgets Qt6::Concurrent)
lcp_use_common(configedit)

target_compile_options(configedit PRIVATE
    -Wall -Wextra -Wpedantic -Wno-unused-parameter)

set_target_properties(configedit PROPERTIES
    WIN32_EXECUTABLE OFF
    MACOSX_BUNDLE OFF)

# Copies Qt next to the executable; a no-op when LCP_BUNDLE_QT is off.
lcp_bundle_qt(configedit)

install(TARGETS configedit RUNTIME DESTINATION bin)
install(FILES configedit.desktop DESTINATION share/applications)
install(FILES icons/configedit.svg DESTINATION share/icons/hicolor/scalable/apps)
