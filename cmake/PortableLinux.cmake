# Settings shared by every tool in the suite, and by each tool when it is
# configured on its own.
#
# Included from the umbrella CMakeLists.txt and from each component's, guarded so
# a component that is being built as part of the suite does not apply it twice.

include_guard(GLOBAL)

# ---------------------------------------------------------------------------
# Locate the Qt that is actually installed, so the common case needs no
# -DCMAKE_PREFIX_PATH. CI and packagers always pass one explicitly, and an
# explicit value is never overridden.
# ---------------------------------------------------------------------------
function(lcp_autodetect_qt)
    if(DEFINED CMAKE_PREFIX_PATH OR DEFINED ENV{CMAKE_PREFIX_PATH} OR DEFINED Qt6_DIR)
        return()
    endif()

    # The arch-specific directory name differs between x86_64 and ARM installs.
    file(GLOB _candidates
        "$ENV{HOME}/Qt/6.*/gcc_64"
        "$ENV{HOME}/Qt/6.*/gcc_arm64")
    if(NOT _candidates)
        return()
    endif()

    list(SORT _candidates)
    list(REVERSE _candidates)
    list(GET _candidates 0 _qt_dir)
    message(STATUS "Using Qt found at ${_qt_dir}")
    set(CMAKE_PREFIX_PATH "${_qt_dir}" PARENT_SCOPE)
endfunction()

# ---------------------------------------------------------------------------
# Output layout and portable-bundle settings.
#
# Everything lands in Bin/linux-<arch>/ so that one directory is the thing that
# ships, and so several components end up sharing a single copy of the bundled
# Qt rather than one each.
# ---------------------------------------------------------------------------
function(lcp_setup_output_and_rpath)
    set(LCP_OUTPUT_DIR "${LCP_TOP_SOURCE_DIR}/Bin/linux-${CMAKE_SYSTEM_PROCESSOR}"
        CACHE INTERNAL "Directory the shipped build is assembled in")

    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${LCP_OUTPUT_DIR}" PARENT_SCOPE)

    if(NOT LCP_BUNDLE_QT)
        return()
    endif()

    #
    # $ORIGIN is a relative reference the loader expands to the directory holding
    # the executable, so lib/ travels with the application wherever the tarball
    # is unpacked - no wrapper script, no LD_LIBRARY_PATH.
    #
    # BUILD_WITH_INSTALL_RPATH applies this to the build output rather than only
    # to an install tree, because here the build output *is* what ships. The side
    # effect is that the binary stops finding the build machine's Qt, which is
    # the point: if it runs, it is genuinely self-contained.
    #
    set(CMAKE_BUILD_WITH_INSTALL_RPATH TRUE PARENT_SCOPE)
    set(CMAKE_INSTALL_RPATH "$ORIGIN/lib" PARENT_SCOPE)

    #
    # Emit the old DT_RPATH rather than DT_RUNPATH.
    #
    # DT_RUNPATH applies only to the object carrying it, while DT_RPATH is
    # inherited down the whole dependency chain. Several bundled libraries depend
    # on other bundled libraries and carry no search path of their own -
    # libxkbcommon-x11 needs libxkbcommon, libxcb-image needs libxcb-util. With
    # DT_RUNPATH those inner dependencies resolve without our lib/ in the search
    # path, so they quietly come from the system instead, and the bundle turns
    # out to be incomplete only on a machine that lacks them - exactly the
    # failure the bundling exists to prevent.
    #
    add_link_options(-Wl,--disable-new-dtags)
endfunction()

# ---------------------------------------------------------------------------
# Attach the Qt-bundling post-build step to a component's executable.
# ---------------------------------------------------------------------------
function(lcp_bundle_qt target)
    if(NOT LCP_BUNDLE_QT)
        return()
    endif()

    # Qt's prefix, derived from a target CMake has already resolved, so this does
    # not depend on how Qt was located.
    get_target_property(_qmake Qt6::qmake IMPORTED_LOCATION)
    get_filename_component(_qt_bin "${_qmake}" DIRECTORY)
    get_filename_component(_qt_prefix "${_qt_bin}" DIRECTORY)

    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND "${LCP_TOP_SOURCE_DIR}/Installer/deploy-linux.sh"
                "${LCP_OUTPUT_DIR}"
                "${_qt_prefix}"
                "$<TARGET_FILE:${target}>"
        COMMENT "Bundling Qt runtime into ${LCP_OUTPUT_DIR}"
        VERBATIM)
endfunction()

# ---------------------------------------------------------------------------
# The suite's shared library (Common/): restarting as root, the desktop user
# behind pkexec, the Help menu, the information bar, the list of tools. Added
# once per build tree -- by the umbrella build, or here by a component that is
# configured on its own.
# ---------------------------------------------------------------------------
function(lcp_use_common target)
    if(NOT TARGET lcp_common)
        add_subdirectory("${LCP_TOP_SOURCE_DIR}/Common" "${CMAKE_BINARY_DIR}/lcp_common")
    endif()
    target_link_libraries(${target} PRIVATE lcp_common)
endfunction()
