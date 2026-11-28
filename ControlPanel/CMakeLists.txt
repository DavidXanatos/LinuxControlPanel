cmake_minimum_required(VERSION 3.21)

project(ControlPanel
    VERSION 1.0.0
    DESCRIPTION "A Windows-style Control Panel for the LinuxCP tools"
    LANGUAGES CXX)

#
# Builds either on its own (cmake -S ControlPanel -B build) or as part of the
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

    find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets)
    qt_standard_project_setup()

    lcp_setup_output_and_rpath()
endif()

qt_add_executable(controlpanel
    src/main.cpp

    src/core/Launcher.h                 src/core/Launcher.cpp

    src/ui/MainWindow.h                 src/ui/MainWindow.cpp
)

# Icons the theme does not have (ConfigEdit's): shown here, and written into
# the user's icon folder by "Add Tools to Start Menu".
qt_add_resources(controlpanel "icons"
    PREFIX "/icons"
    BASE "${LCP_TOP_SOURCE_DIR}/ConfigEdit/icons"
    FILES "${LCP_TOP_SOURCE_DIR}/ConfigEdit/icons/configedit.svg")

target_include_directories(controlpanel PRIVATE src)

target_link_libraries(controlpanel PRIVATE Qt6::Widgets)
lcp_use_common(controlpanel)

target_compile_options(controlpanel PRIVATE
    -Wall -Wextra -Wpedantic -Wno-unused-parameter)

set_target_properties(controlpanel PROPERTIES
    WIN32_EXECUTABLE OFF
    MACOSX_BUNDLE OFF)

# Copies Qt next to the executable; a no-op when LCP_BUNDLE_QT is off.
lcp_bundle_qt(controlpanel)

install(TARGETS controlpanel RUNTIME DESTINATION bin)
install(FILES controlpanel.desktop DESTINATION share/applications)
