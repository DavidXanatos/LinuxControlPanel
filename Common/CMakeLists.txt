#
# What every tool of the suite shares: restarting as root, who the desktop
# user is behind pkexec, the application setup and Help menu, the look
# (style and icons) the user chose, the yellow information bar, the list of
# the suite's tools, and the suite's own icons.
#
# A static library, built once per build tree: the umbrella CMakeLists adds it
# first, a component configured on its own adds it itself (see
# lcp_use_common() in cmake/PortableLinux.cmake).
#
if(TARGET lcp_common)
    return()
endif()

add_library(lcp_common STATIC
    src/lcp/Elevation.h                 src/lcp/Elevation.cpp
    src/lcp/RootRestart.h               src/lcp/RootRestart.cpp
    src/lcp/AppShell.h                  src/lcp/AppShell.cpp
    src/lcp/Appearance.h                src/lcp/Appearance.cpp
    src/lcp/InfoBanner.h                src/lcp/InfoBanner.cpp
    src/lcp/Components.h                src/lcp/Components.cpp
)

target_include_directories(lcp_common PUBLIC src)
target_link_libraries(lcp_common PUBLIC Qt6::Widgets)
target_compile_options(lcp_common PRIVATE -Wall -Wextra -Wpedantic -Wno-unused-parameter)
set_target_properties(lcp_common PROPERTIES AUTOMOC ON)

# The built-in icon theme ("linuxcp"): one 50x50 PNG per icon the tools use,
# drawn by icons/generator (see icons/README.md). In the resources under
# :/lcp/icons/linuxcp, so every tool carries it.
file(GLOB LCP_ICON_FILES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/icons/linuxcp/50x50/*.png)
qt_add_resources(lcp_common "lcp_icons"
    PREFIX "/lcp/icons"
    BASE ${CMAKE_CURRENT_SOURCE_DIR}/icons
    FILES ${CMAKE_CURRENT_SOURCE_DIR}/icons/linuxcp/index.theme ${LCP_ICON_FILES})
