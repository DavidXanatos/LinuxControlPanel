cmake_minimum_required(VERSION 3.21)

project(UserManager
    VERSION 1.0.0
    DESCRIPTION "Windows-style Local Users and Groups for Linux"
    LANGUAGES CXX)

#
# Builds either on its own (cmake -S UserManager -B build) or as part of the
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

qt_add_executable(usermanager
    src/main.cpp

    src/core/Accounts.h                 src/core/Accounts.cpp
    src/core/AccountTool.h              src/core/AccountTool.cpp

    src/model/AccountModels.h           src/model/AccountModels.cpp

    src/ui/UserDialog.h                 src/ui/UserDialog.cpp
    src/ui/GroupDialog.h                src/ui/GroupDialog.cpp
    src/ui/MainWindow.h                 src/ui/MainWindow.cpp
)

target_include_directories(usermanager PRIVATE src)

target_link_libraries(usermanager PRIVATE Qt6::Widgets Qt6::Concurrent)
lcp_use_common(usermanager)

target_compile_options(usermanager PRIVATE
    -Wall -Wextra -Wpedantic -Wno-unused-parameter)

set_target_properties(usermanager PROPERTIES
    WIN32_EXECUTABLE OFF
    MACOSX_BUNDLE OFF)

# Copies Qt next to the executable; a no-op when LCP_BUNDLE_QT is off.
lcp_bundle_qt(usermanager)

install(TARGETS usermanager RUNTIME DESTINATION bin)
install(FILES usermanager.desktop DESTINATION share/applications)
