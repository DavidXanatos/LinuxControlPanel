cmake_minimum_required(VERSION 3.21)

project(DeviceManager
    VERSION 1.0.0
    DESCRIPTION "Windows-style Device Manager for Linux"
    LANGUAGES CXX)

#
# Builds either on its own (cmake -S DeviceManager -B build) or as part of the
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

qt_add_executable(devicemanager
    src/main.cpp

    src/core/Category.h                 src/core/Category.cpp
    src/core/SysfsUtil.h                src/core/SysfsUtil.cpp
    src/core/HwIds.h                    src/core/HwIds.cpp
    src/core/Edid.h                     src/core/Edid.cpp
    src/core/DeviceInfo.h               src/core/DeviceInfo.cpp
    src/core/DeviceScanner.h            src/core/DeviceScanner.cpp
    src/core/Classifier.h               src/core/Classifier.cpp
    src/core/SystemProfile.h            src/core/SystemProfile.cpp
    src/core/ToolRunner.h               src/core/ToolRunner.cpp
    src/core/Report.h                   src/core/Report.cpp

    src/model/TreeItem.h                src/model/TreeItem.cpp
    src/model/TreeBuilder.h             src/model/TreeBuilder.cpp
    src/model/DeviceTreeModel.h         src/model/DeviceTreeModel.cpp
    src/model/DeviceFilterProxy.h       src/model/DeviceFilterProxy.cpp

    src/ui/IconProvider.h               src/ui/IconProvider.cpp
    src/ui/PropertyTable.h              src/ui/PropertyTable.cpp
    src/ui/TextOutputPane.h             src/ui/TextOutputPane.cpp
    src/ui/PropertiesDialog.h           src/ui/PropertiesDialog.cpp
    src/ui/DeviceSummaryPane.h          src/ui/DeviceSummaryPane.cpp
    src/ui/MainWindow.h                 src/ui/MainWindow.cpp
)

target_include_directories(devicemanager PRIVATE src)

target_link_libraries(devicemanager PRIVATE Qt6::Widgets Qt6::Concurrent)
lcp_use_common(devicemanager)

target_compile_options(devicemanager PRIVATE
    -Wall -Wextra -Wpedantic -Wno-unused-parameter)

set_target_properties(devicemanager PROPERTIES
    WIN32_EXECUTABLE OFF
    MACOSX_BUNDLE OFF)

# Copies Qt next to the executable; a no-op when LCP_BUNDLE_QT is off.
lcp_bundle_qt(devicemanager)

install(TARGETS devicemanager RUNTIME DESTINATION bin)
install(FILES devicemanager.desktop DESTINATION share/applications)
