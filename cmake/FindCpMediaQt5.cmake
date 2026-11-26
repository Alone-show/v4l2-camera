# Locates Qt 5 through `qmake -query`.
#
# Vendor sysroots frequently ship a Qt built with qmake only, without the
# Qt5Config.cmake package files that CMake's find_package(Qt5) needs. The
# qmake (and moc) binaries in the Qt bin directory are host executables, so
# they can be queried/run even when cross-compiling.

function(cpmedia_find_qt5_via_qmake)
    if(TARGET Qt5::Core AND TARGET Qt5::Widgets AND TARGET Qt5::moc)
        return()
    endif()

    if(DEFINED CPMEDIA_QMAKE_HINT AND EXISTS "${CPMEDIA_QMAKE_HINT}")
        set(_cpmedia_qmake "${CPMEDIA_QMAKE_HINT}")
    else()
        find_program(_cpmedia_qmake NAMES qmake qmake-qt5)
    endif()

    if(NOT _cpmedia_qmake)
        message(FATAL_ERROR
            "qmake was not found. Set Qt5_DIR/CMAKE_PREFIX_PATH, or set "
            "CPMEDIA_QMAKE_HINT to the qmake executable."
        )
    endif()

    foreach(query
            QT_INSTALL_PREFIX
            QT_INSTALL_HEADERS
            QT_INSTALL_LIBS
            QT_HOST_LIBEXECS
            QT_INSTALL_LIBEXECS)
        execute_process(
            COMMAND ${_cpmedia_qmake} -query ${query}
            OUTPUT_VARIABLE _cpmedia_${query}
            OUTPUT_STRIP_TRAILING_WHITESPACE
            ERROR_QUIET
        )
    endforeach()

    if(NOT _cpmedia_QT_INSTALL_HEADERS OR NOT _cpmedia_QT_INSTALL_LIBS)
        message(FATAL_ERROR "qmake -query did not return Qt install paths")
    endif()

    # moc emits architecture-independent code: prefer the host binary bundled
    # with the Qt install, never the target libexec binary.
    set(_cpmedia_moc "")
    if(EXISTS "${_cpmedia_QT_INSTALL_PREFIX}/bin/moc")
        set(_cpmedia_moc "${_cpmedia_QT_INSTALL_PREFIX}/bin/moc")
    elseif(NOT _cpmedia_QT_HOST_LIBEXECS MATCHES "Unknown"
           AND EXISTS "${_cpmedia_QT_HOST_LIBEXECS}/moc")
        set(_cpmedia_moc "${_cpmedia_QT_HOST_LIBEXECS}/moc")
    elseif(NOT _cpmedia_QT_INSTALL_LIBEXECS MATCHES "Unknown"
           AND EXISTS "${_cpmedia_QT_INSTALL_LIBEXECS}/moc")
        set(_cpmedia_moc "${_cpmedia_QT_INSTALL_LIBEXECS}/moc")
    else()
        find_program(_cpmedia_moc NAMES moc)
    endif()

    foreach(module Core Gui Widgets OpenGL)
        if(NOT TARGET Qt5::${module})
            find_library(_cpmedia_qt5_${module}_library
                NAMES Qt5${module}
                PATHS "${_cpmedia_QT_INSTALL_LIBS}"
                NO_DEFAULT_PATH
            )
            if(NOT _cpmedia_qt5_${module}_library)
                message(FATAL_ERROR
                    "Qt5${module} library not found under ${_cpmedia_QT_INSTALL_LIBS}"
                )
            endif()

            add_library(Qt5::${module} UNKNOWN IMPORTED)
            set_target_properties(Qt5::${module} PROPERTIES
                IMPORTED_LOCATION "${_cpmedia_qt5_${module}_library}"
                INTERFACE_INCLUDE_DIRECTORIES
                    "${_cpmedia_QT_INSTALL_HEADERS};${_cpmedia_QT_INSTALL_HEADERS}/Qt${module}"
                INTERFACE_COMPILE_DEFINITIONS "QT_${module}_LIB"
            )
        endif()
    endforeach()

    set_target_properties(Qt5::Gui PROPERTIES
        INTERFACE_LINK_LIBRARIES "Qt5::Core")
    set_target_properties(Qt5::Widgets PROPERTIES
        INTERFACE_LINK_LIBRARIES "Qt5::Gui;Qt5::Core")
    set_target_properties(Qt5::OpenGL PROPERTIES
        INTERFACE_LINK_LIBRARIES "Qt5::Gui;Qt5::Core")

    if(NOT TARGET Qt5::moc)
        add_executable(Qt5::moc IMPORTED)
        set_target_properties(Qt5::moc PROPERTIES IMPORTED_LOCATION "${_cpmedia_moc}")
    endif()

    set(Qt5_FOUND TRUE PARENT_SCOPE)
endfunction()
