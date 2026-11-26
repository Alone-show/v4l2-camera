cmake_minimum_required(VERSION 3.16)

project(cpmedia-camera VERSION 1.0.0 LANGUAGES CXX)

option(CPMEDIA_BUILD_WIDGETS "Build the Qt OpenGL preview widget library" ON)
option(CPMEDIA_BUILD_EXAMPLES "Build the SDK examples" ON)
option(CPMEDIA_BUILD_TESTS "Build the unit tests" ON)
option(BUILD_SHARED_LIBS "Build cpmedia-camera as shared libraries" ON)
option(CPMEDIA_ANDROID_DEBUG_MEDIA_CTL_SU "Use board-provided su for media-ctl in Android Debug builds" OFF)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

find_package(Threads REQUIRED)

set(CPMEDIA_CORE_SOURCES
    src/core/version.cpp
    src/core/types.cpp
    src/core/log.cpp
    src/core/process.cpp
    src/core/media_topology_parser.cpp
    src/core/device_enumerator.cpp
    src/core/sensor_configurator.cpp
    src/core/frame.cpp
    src/core/video_source.cpp
    src/core/camera_session.cpp
)

add_library(cpmedia-camera-core ${CPMEDIA_CORE_SOURCES})
add_library(cpmedia::core ALIAS cpmedia-camera-core)

target_compile_features(cpmedia-camera-core PUBLIC cxx_std_17)
target_compile_definitions(cpmedia-camera-core PRIVATE CPMEDIA_CAMERA_BUILD)
if(ANDROID AND CPMEDIA_ANDROID_DEBUG_MEDIA_CTL_SU)
    target_compile_definitions(cpmedia-camera-core PRIVATE
        $<$<CONFIG:Debug>:CPMEDIA_ANDROID_MEDIA_CTL_SU>
    )
endif()
target_include_directories(cpmedia-camera-core
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/core
)
target_link_libraries(cpmedia-camera-core PUBLIC Threads::Threads)

set_target_properties(cpmedia-camera-core PROPERTIES
    VERSION ${PROJECT_VERSION}
    SOVERSION 1
    EXPORT_NAME Core
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
)
if(ANDROID)
    set_target_properties(cpmedia-camera-core PROPERTIES VERSION "" SOVERSION "")
endif()

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(cpmedia-camera-core PRIVATE -Wall -Wextra)
endif()

set(CPMEDIA_INSTALL_TARGETS cpmedia-camera-core)

# ---------------------------------------------------------------------------
# Widgets module (optional, Qt 5)
# ---------------------------------------------------------------------------

if(CPMEDIA_BUILD_WIDGETS)
    find_package(Qt5 COMPONENTS Core Gui Widgets OpenGL QUIET)
    if(NOT Qt5_FOUND OR NOT TARGET Qt5::Widgets)
        list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
        include(FindCpMediaQt5)
        cpmedia_find_qt5_via_qmake()
    endif()

    if(NOT TARGET Qt5::Widgets OR NOT TARGET Qt5::OpenGL)
        message(FATAL_ERROR "Qt5 Widgets/OpenGL not found. Set Qt5_DIR or CMAKE_PREFIX_PATH.")
    endif()

    get_target_property(CPMEDIA_MOC_EXECUTABLE Qt5::moc IMPORTED_LOCATION)
    if(NOT CPMEDIA_MOC_EXECUTABLE)
        find_program(CPMEDIA_MOC_EXECUTABLE NAMES moc)
    endif()
    if(NOT CPMEDIA_MOC_EXECUTABLE)
        message(FATAL_ERROR "moc not found")
    endif()

    set(CPMEDIA_WIDGETS_HEADERS
        include/cpmedia/camera/camera_grid_view.h
        include/cpmedia/camera/qt_session_adapter.h
    )
    set(CPMEDIA_WIDGETS_SOURCES
        src/widgets/camera_grid_view.cpp
        src/widgets/qt_session_adapter.cpp
    )

    foreach(header ${CPMEDIA_WIDGETS_HEADERS})
        get_filename_component(name ${header} NAME_WE)
        set(moc_file ${CMAKE_CURRENT_BINARY_DIR}/moc_${name}.cpp)
        add_custom_command(
            OUTPUT ${moc_file}
            COMMAND ${CPMEDIA_MOC_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/${header} -o ${moc_file}
            DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/${header}
            COMMENT "moc ${header}"
            VERBATIM
        )
        list(APPEND CPMEDIA_WIDGETS_SOURCES ${moc_file})
    endforeach()

    add_library(cpmedia-camera-widgets ${CPMEDIA_WIDGETS_SOURCES})
    add_library(cpmedia::widgets ALIAS cpmedia-camera-widgets)

    target_compile_features(cpmedia-camera-widgets PUBLIC cxx_std_17)
    target_compile_definitions(cpmedia-camera-widgets PRIVATE CPMEDIA_CAMERA_BUILD)
    target_include_directories(cpmedia-camera-widgets
        PUBLIC
            $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
            $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    )
    target_link_libraries(cpmedia-camera-widgets
        PUBLIC
            cpmedia-camera-core
            Qt5::Widgets
            Qt5::OpenGL
    )

    find_library(EGL_LIBRARY NAMES EGL)
    find_library(GLES_LIBRARY NAMES GLESv2)
    if(EGL_LIBRARY)
        target_link_libraries(cpmedia-camera-widgets PRIVATE ${EGL_LIBRARY})
    endif()
    if(GLES_LIBRARY)
        target_link_libraries(cpmedia-camera-widgets PRIVATE ${GLES_LIBRARY})
    endif()

    set_target_properties(cpmedia-camera-widgets PROPERTIES
        VERSION ${PROJECT_VERSION}
        SOVERSION 1
        EXPORT_NAME Widgets
        CXX_VISIBILITY_PRESET hidden
        VISIBILITY_INLINES_HIDDEN ON
    )
    if(ANDROID)
        set_target_properties(cpmedia-camera-widgets PROPERTIES VERSION "" SOVERSION "")
    endif()

    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(cpmedia-camera-widgets PRIVATE -Wall -Wextra)
    endif()

    list(APPEND CPMEDIA_INSTALL_TARGETS cpmedia-camera-widgets)
endif()

# ---------------------------------------------------------------------------
# Examples
# ---------------------------------------------------------------------------

if(CPMEDIA_BUILD_EXAMPLES)
    add_executable(cpmedia-headless-capture
        examples/headless-capture/main.cpp
    )
    target_link_libraries(cpmedia-headless-capture PRIVATE cpmedia-camera-core)

    add_executable(cpmedia-minimal-core
        examples/minimal-core/main.cpp
    )
    target_link_libraries(cpmedia-minimal-core PRIVATE cpmedia-camera-core)

    if(CPMEDIA_BUILD_WIDGETS)
        set(CPMEDIA_PREVIEW_SOURCES
            examples/preview-app/main.cpp
            examples/preview-app/mainwindow.cpp
            examples/preview-app/cli/commandlineoptions.cpp
            examples/preview-app/cli/headlessrunner.cpp
        )
        if(ANDROID)
            add_library(CPMediaCameraPreview SHARED ${CPMEDIA_PREVIEW_SOURCES})
        else()
            add_executable(CPMediaCameraPreview ${CPMEDIA_PREVIEW_SOURCES})
        endif()
        target_include_directories(CPMediaCameraPreview PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/examples/preview-app
        )
        target_link_libraries(CPMediaCameraPreview PRIVATE
            cpmedia-camera-core
            cpmedia-camera-widgets
        )
        # MainWindow and the CLI helpers declare Q_OBJECT classes.
        get_target_property(CPMEDIA_PREVIEW_MOC Qt5::moc IMPORTED_LOCATION)
        foreach(header mainwindow cli/headlessrunner)
            get_filename_component(name ${header} NAME_WE)
            set(moc_file ${CMAKE_CURRENT_BINARY_DIR}/moc_preview_${name}.cpp)
            add_custom_command(
                OUTPUT ${moc_file}
                COMMAND ${CPMEDIA_PREVIEW_MOC}
                        ${CMAKE_CURRENT_SOURCE_DIR}/examples/preview-app/${header}.h
                        -o ${moc_file}
                DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/examples/preview-app/${header}.h
                COMMENT "moc ${header}.h"
                VERBATIM
            )
            target_sources(CPMediaCameraPreview PRIVATE ${moc_file})
        endforeach()
        if(ANDROID)
            include(cmake/CpMediaAndroidApk.cmake)
        endif()
    endif()
endif()

# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------

if(CPMEDIA_BUILD_TESTS AND NOT CMAKE_CROSSCOMPILING)
    enable_testing()

    add_executable(cpmedia-test-topology
        tests/test_topology.cpp
        src/core/media_topology_parser.cpp
    )
    target_include_directories(cpmedia-test-topology PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_CURRENT_SOURCE_DIR}/src/core
    )
    add_test(NAME topology COMMAND cpmedia-test-topology)

    add_executable(cpmedia-test-sensor-config tests/test_sensor_config.cpp)
    target_link_libraries(cpmedia-test-sensor-config PRIVATE cpmedia-camera-core)
    add_test(NAME sensor_config COMMAND cpmedia-test-sensor-config)

    set(CPMEDIA_ANDROID_SENSOR_TEST_SOURCES
        tests/test_sensor_config.cpp
        src/core/sensor_configurator.cpp
        src/core/process.cpp
        src/core/log.cpp
        src/core/types.cpp
    )
    foreach(mode IN ITEMS direct su)
        set(test_target "cpmedia-test-android-sensor-config-${mode}")
        add_executable(${test_target} ${CPMEDIA_ANDROID_SENSOR_TEST_SOURCES})
        target_include_directories(${test_target} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
        target_compile_definitions(${test_target} PRIVATE CPMEDIA_TEST_ANDROID_MEDIA_CTL)
        if(mode STREQUAL "su")
            target_compile_definitions(${test_target} PRIVATE CPMEDIA_ANDROID_MEDIA_CTL_SU)
        endif()
        target_link_libraries(${test_target} PRIVATE Threads::Threads)
        add_test(NAME android_sensor_config_${mode} COMMAND ${test_target})
    endforeach()

    add_executable(cpmedia-test-frame
        tests/test_frame.cpp
        src/core/frame.cpp
    )
    target_include_directories(cpmedia-test-frame PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_CURRENT_SOURCE_DIR}/src/core
    )
    add_test(NAME frame COMMAND cpmedia-test-frame)

    add_executable(cpmedia-test-headers tests/test_headers.cpp)
    target_link_libraries(cpmedia-test-headers PRIVATE cpmedia-camera-core)
    add_test(NAME headers COMMAND cpmedia-test-headers)

    add_executable(cpmedia-test-session tests/test_session.cpp)
    target_link_libraries(cpmedia-test-session PRIVATE cpmedia-camera-core)
    add_test(NAME session COMMAND cpmedia-test-session)
endif()

# ---------------------------------------------------------------------------
# Install / packaging
# ---------------------------------------------------------------------------

install(TARGETS ${CPMEDIA_INSTALL_TARGETS}
    EXPORT CpMediaCameraTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)

if(CPMEDIA_BUILD_WIDGETS)
    install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
else()
    install(DIRECTORY include/cpmedia DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
        PATTERN "camera_grid_view.h" EXCLUDE
        PATTERN "qt_session_adapter.h" EXCLUDE
    )
endif()

set(CPMEDIA_CMAKE_INSTALL_DIR ${CMAKE_INSTALL_LIBDIR}/cmake/CpMediaCamera)

install(EXPORT CpMediaCameraTargets
    FILE CpMediaCameraTargets.cmake
    NAMESPACE cpmedia::
    DESTINATION ${CPMEDIA_CMAKE_INSTALL_DIR}
)

configure_package_config_file(
    cmake/CpMediaCameraConfig.cmake.in
    ${CMAKE_CURRENT_BINARY_DIR}/CpMediaCameraConfig.cmake
    INSTALL_DESTINATION ${CPMEDIA_CMAKE_INSTALL_DIR}
)

write_basic_package_version_file(
    ${CMAKE_CURRENT_BINARY_DIR}/CpMediaCameraConfigVersion.cmake
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion
)

install(FILES
    ${CMAKE_CURRENT_BINARY_DIR}/CpMediaCameraConfig.cmake
    ${CMAKE_CURRENT_BINARY_DIR}/CpMediaCameraConfigVersion.cmake
    DESTINATION ${CPMEDIA_CMAKE_INSTALL_DIR}
)

if(CPMEDIA_BUILD_WIDGETS)
    install(FILES cmake/FindCpMediaQt5.cmake
        DESTINATION ${CPMEDIA_CMAKE_INSTALL_DIR})
endif()

configure_file(packaging/cpmedia-camera-core.pc.in
    ${CMAKE_CURRENT_BINARY_DIR}/cpmedia-camera-core.pc @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/cpmedia-camera-core.pc
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/pkgconfig)

if(CPMEDIA_BUILD_WIDGETS)
    configure_file(packaging/cpmedia-camera-widgets.pc.in
        ${CMAKE_CURRENT_BINARY_DIR}/cpmedia-camera-widgets.pc @ONLY)
    install(FILES ${CMAKE_CURRENT_BINARY_DIR}/cpmedia-camera-widgets.pc
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/pkgconfig)
endif()

configure_file(packaging/cpmedia-camera.pri.in
    ${CMAKE_CURRENT_BINARY_DIR}/cpmedia-camera.pri @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/cpmedia-camera.pri
    DESTINATION ${CMAKE_INSTALL_LIBDIR})
