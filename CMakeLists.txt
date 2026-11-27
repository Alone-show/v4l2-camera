cmake_minimum_required(VERSION 3.16)

project(v4l-cam VERSION 2.0.0 LANGUAGES CXX)

option(V4L_CAM_BUILD_WIDGETS "Build the Qt OpenGL preview widget library" ON)
option(V4L_CAM_BUILD_EXAMPLES "Build the SDK examples" ON)
option(V4L_CAM_BUILD_TESTS "Build the unit tests" ON)
option(BUILD_SHARED_LIBS "Build v4l-cam as shared libraries" ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

find_package(Threads REQUIRED)

set(V4L_CAM_CORE_SOURCES
    src/core/version.cpp
    src/core/types.cpp
    src/core/log.cpp
    src/core/process.cpp
    src/core/media_topology_parser.cpp
    src/core/device_enumerator.cpp
    src/core/sensor_configurator.cpp
    src/core/frame.cpp
    src/core/video_source.cpp
    src/core/camera_manager.cpp
)

add_library(v4l-cam-core ${V4L_CAM_CORE_SOURCES})
add_library(v4l::core ALIAS v4l-cam-core)

target_compile_features(v4l-cam-core PUBLIC cxx_std_17)
target_compile_definitions(v4l-cam-core PRIVATE V4L_CAM_BUILD)
target_include_directories(v4l-cam-core
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/core
)
target_link_libraries(v4l-cam-core PUBLIC Threads::Threads)

set_target_properties(v4l-cam-core PROPERTIES
    VERSION ${PROJECT_VERSION}
    SOVERSION ${PROJECT_VERSION_MAJOR}
    EXPORT_NAME Core
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
)
if(ANDROID)
    set_target_properties(v4l-cam-core PROPERTIES VERSION "" SOVERSION "")
    # Qt 5.15's Android CMake support sets CMAKE_LIBRARY_OUTPUT_DIRECTORY when
    # find_package(Qt5) runs, but v4l-cam-core is defined before that. Put it
    # in the APK libs directory explicitly so androiddeployqt/Gradle find it.
    if(V4L_CAM_BUILD_WIDGETS AND V4L_CAM_BUILD_EXAMPLES)
        set_target_properties(v4l-cam-core PROPERTIES
            LIBRARY_OUTPUT_DIRECTORY
            "${CMAKE_BINARY_DIR}/android-build/libs/${ANDROID_ABI}")
    endif()
endif()

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(v4l-cam-core PRIVATE -Wall -Wextra)
endif()

set(V4L_CAM_INSTALL_TARGETS v4l-cam-core)

# ---------------------------------------------------------------------------
# Widgets module (optional, Qt 5)
# ---------------------------------------------------------------------------

if(V4L_CAM_BUILD_WIDGETS)
    if(ANDROID AND V4L_CAM_BUILD_EXAMPLES)
        # androiddeployqt looks for lib<V4lCamPreview>_<abi>.so and reads
        # <build>/android_deployment_settings.json, which
        # Qt5AndroidSupport.cmake generates during find_package(Qt5) below.
        set(QT_ANDROID_APPLICATION_BINARY V4lCamPreview)
        set(ANDROID_PACKAGE_SOURCE_DIR "${CMAKE_BINARY_DIR}/preview-apk/package")
        set(ANDROID_SDK_PLATFORM "android-31" CACHE STRING
            "Android SDK platform used by androiddeployqt")

        # Qt Creator 18 does not propagate a CMake target's working directory
        # to BuildTargetInfo, so its Android APK step cannot locate the
        # deployment settings next to the build tree by itself. Export the
        # path through the CMake cache, which Qt Creator reads from
        # CMakeTargetNode::data().
        set(ANDROID_DEPLOYMENT_SETTINGS_FILE
            "${CMAKE_BINARY_DIR}/android_deployment_settings.json"
            CACHE FILEPATH "androiddeployqt deployment settings for Qt Creator")
    endif()

    find_package(Qt5 COMPONENTS Core Gui Widgets OpenGL QUIET)
    if(NOT Qt5_FOUND OR NOT TARGET Qt5::Widgets)
        list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
        include(FindV4lCamQt5)
        v4l_cam_find_qt5_via_qmake()
    endif()

    if(NOT TARGET Qt5::Widgets OR NOT TARGET Qt5::OpenGL)
        message(FATAL_ERROR "Qt5 Widgets/OpenGL not found. Set Qt5_DIR or CMAKE_PREFIX_PATH.")
    endif()

    get_target_property(V4L_CAM_MOC_EXECUTABLE Qt5::moc IMPORTED_LOCATION)
    if(NOT V4L_CAM_MOC_EXECUTABLE)
        find_program(V4L_CAM_MOC_EXECUTABLE NAMES moc)
    endif()
    if(NOT V4L_CAM_MOC_EXECUTABLE)
        message(FATAL_ERROR "moc not found")
    endif()

    set(V4L_CAM_WIDGETS_HEADERS
        include/v4l/camera/camera_grid_view.h
    )
    set(V4L_CAM_WIDGETS_SOURCES
        src/widgets/camera_grid_view.cpp
    )

    foreach(header ${V4L_CAM_WIDGETS_HEADERS})
        get_filename_component(name ${header} NAME_WE)
        set(moc_file ${CMAKE_CURRENT_BINARY_DIR}/moc_${name}.cpp)
        add_custom_command(
            OUTPUT ${moc_file}
            COMMAND ${V4L_CAM_MOC_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/${header} -o ${moc_file}
            DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/${header}
            COMMENT "moc ${header}"
            VERBATIM
        )
        list(APPEND V4L_CAM_WIDGETS_SOURCES ${moc_file})
    endforeach()

    add_library(v4l-cam-widgets ${V4L_CAM_WIDGETS_SOURCES})
    add_library(v4l::widgets ALIAS v4l-cam-widgets)

    target_compile_features(v4l-cam-widgets PUBLIC cxx_std_17)
    target_compile_definitions(v4l-cam-widgets PRIVATE V4L_CAM_BUILD)
    target_include_directories(v4l-cam-widgets
        PUBLIC
            $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
            $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    )
    target_link_libraries(v4l-cam-widgets
        PUBLIC
            v4l-cam-core
            Qt5::Widgets
            Qt5::OpenGL
    )

    find_library(EGL_LIBRARY NAMES EGL)
    find_library(GLES_LIBRARY NAMES GLESv2)
    if(EGL_LIBRARY)
        target_link_libraries(v4l-cam-widgets PRIVATE ${EGL_LIBRARY})
    endif()
    if(GLES_LIBRARY)
        target_link_libraries(v4l-cam-widgets PRIVATE ${GLES_LIBRARY})
    endif()

    set_target_properties(v4l-cam-widgets PROPERTIES
        VERSION ${PROJECT_VERSION}
        SOVERSION ${PROJECT_VERSION_MAJOR}
        EXPORT_NAME Widgets
        CXX_VISIBILITY_PRESET hidden
        VISIBILITY_INLINES_HIDDEN ON
    )
    if(ANDROID)
        set_target_properties(v4l-cam-widgets PROPERTIES VERSION "" SOVERSION "")
    endif()

    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(v4l-cam-widgets PRIVATE -Wall -Wextra)
    endif()

    list(APPEND V4L_CAM_INSTALL_TARGETS v4l-cam-widgets)
endif()

# ---------------------------------------------------------------------------
# Examples
# ---------------------------------------------------------------------------

if(V4L_CAM_BUILD_EXAMPLES)
    add_executable(v4l-cam-headless-capture
        examples/headless-capture/main.cpp
    )
    target_link_libraries(v4l-cam-headless-capture PRIVATE v4l-cam-core)

    add_executable(v4l-cam-minimal-core
        examples/minimal-core/main.cpp
    )
    target_link_libraries(v4l-cam-minimal-core PRIVATE v4l-cam-core)

    if(V4L_CAM_BUILD_WIDGETS)
        set(V4L_CAM_PREVIEW_SOURCES
            examples/preview-app/main.cpp
            examples/preview-app/mainwindow.cpp
            examples/preview-app/cli/commandlineoptions.cpp
            examples/preview-app/cli/headlessrunner.cpp
        )
        if(ANDROID)
            add_library(V4lCamPreview SHARED ${V4L_CAM_PREVIEW_SOURCES})
        else()
            add_executable(V4lCamPreview ${V4L_CAM_PREVIEW_SOURCES})
        endif()
        target_include_directories(V4lCamPreview PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/examples/preview-app
        )
        target_link_libraries(V4lCamPreview PRIVATE
            v4l-cam-core
            v4l-cam-widgets
        )
        # MainWindow and the CLI helpers declare Q_OBJECT classes.
        get_target_property(V4L_CAM_PREVIEW_MOC Qt5::moc IMPORTED_LOCATION)
        foreach(header mainwindow cli/headlessrunner)
            get_filename_component(name ${header} NAME_WE)
            set(moc_file ${CMAKE_CURRENT_BINARY_DIR}/moc_preview_${name}.cpp)
            add_custom_command(
                OUTPUT ${moc_file}
                COMMAND ${V4L_CAM_PREVIEW_MOC}
                        ${CMAKE_CURRENT_SOURCE_DIR}/examples/preview-app/${header}.h
                        -o ${moc_file}
                DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/examples/preview-app/${header}.h
                COMMENT "moc ${header}.h"
                VERBATIM
            )
            target_sources(V4lCamPreview PRIVATE ${moc_file})
        endforeach()
        if(ANDROID)
            include(cmake/V4lCamAndroidApk.cmake)
            if(TARGET apk)
                add_dependencies(apk V4lCamPreview)
            endif()
        endif()
    endif()
endif()

# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------

if(V4L_CAM_BUILD_TESTS AND NOT CMAKE_CROSSCOMPILING)
    enable_testing()

    add_executable(v4l-cam-test-topology
        tests/test_topology.cpp
        src/core/media_topology_parser.cpp
    )
    target_include_directories(v4l-cam-test-topology PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_CURRENT_SOURCE_DIR}/src/core
    )
    add_test(NAME topology COMMAND v4l-cam-test-topology)

    add_executable(v4l-cam-test-sensor-config tests/test_sensor_config.cpp)
    target_link_libraries(v4l-cam-test-sensor-config PRIVATE v4l-cam-core)
    add_test(NAME sensor_config COMMAND v4l-cam-test-sensor-config)

    set(V4L_CAM_ANDROID_SENSOR_TEST_SOURCES
        tests/test_sensor_config.cpp
        src/core/sensor_configurator.cpp
        src/core/process.cpp
        src/core/log.cpp
        src/core/types.cpp
    )
    add_executable(v4l-cam-test-android-sensor-config ${V4L_CAM_ANDROID_SENSOR_TEST_SOURCES})
    target_include_directories(v4l-cam-test-android-sensor-config PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
    )
    target_compile_definitions(v4l-cam-test-android-sensor-config PRIVATE
        V4L_CAM_TEST_ANDROID_MEDIA_CTL
    )
    target_link_libraries(v4l-cam-test-android-sensor-config PRIVATE Threads::Threads)
    add_test(NAME android_sensor_config COMMAND v4l-cam-test-android-sensor-config)

    add_executable(v4l-cam-test-frame
        tests/test_frame.cpp
        src/core/frame.cpp
    )
    target_include_directories(v4l-cam-test-frame PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_CURRENT_SOURCE_DIR}/src/core
    )
    add_test(NAME frame COMMAND v4l-cam-test-frame)

    add_executable(v4l-cam-test-headers tests/test_headers.cpp)
    target_link_libraries(v4l-cam-test-headers PRIVATE v4l-cam-core)
    add_test(NAME headers COMMAND v4l-cam-test-headers)

    add_executable(v4l-cam-test-camera-manager tests/test_camera_manager.cpp)
    target_link_libraries(v4l-cam-test-camera-manager PRIVATE v4l-cam-core)
    add_test(NAME camera-manager COMMAND v4l-cam-test-camera-manager)

    add_executable(v4l-cam-test-camera-manager-lifecycle
        tests/test_camera_manager_lifecycle.cpp
        src/core/camera_manager.cpp
    )
    target_include_directories(v4l-cam-test-camera-manager-lifecycle PRIVATE include)
    target_link_libraries(v4l-cam-test-camera-manager-lifecycle PRIVATE Threads::Threads)
    add_test(NAME camera-manager-lifecycle COMMAND v4l-cam-test-camera-manager-lifecycle)
endif()

# ---------------------------------------------------------------------------
# Install / packaging
# ---------------------------------------------------------------------------

install(TARGETS ${V4L_CAM_INSTALL_TARGETS}
    EXPORT V4lCamTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)

if(V4L_CAM_BUILD_WIDGETS)
    install(DIRECTORY include/v4l DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
else()
    install(DIRECTORY include/v4l DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
        PATTERN "camera_grid_view.h" EXCLUDE
    )
endif()

set(V4L_CAM_CMAKE_INSTALL_DIR ${CMAKE_INSTALL_LIBDIR}/cmake/V4lCam)

install(EXPORT V4lCamTargets
    FILE V4lCamTargets.cmake
    NAMESPACE v4l::
    DESTINATION ${V4L_CAM_CMAKE_INSTALL_DIR}
)

configure_package_config_file(
    cmake/V4lCamConfig.cmake.in
    ${CMAKE_CURRENT_BINARY_DIR}/V4lCamConfig.cmake
    INSTALL_DESTINATION ${V4L_CAM_CMAKE_INSTALL_DIR}
)

write_basic_package_version_file(
    ${CMAKE_CURRENT_BINARY_DIR}/V4lCamConfigVersion.cmake
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion
)

install(FILES
    ${CMAKE_CURRENT_BINARY_DIR}/V4lCamConfig.cmake
    ${CMAKE_CURRENT_BINARY_DIR}/V4lCamConfigVersion.cmake
    DESTINATION ${V4L_CAM_CMAKE_INSTALL_DIR}
)

if(V4L_CAM_BUILD_WIDGETS)
    install(FILES cmake/FindV4lCamQt5.cmake
        DESTINATION ${V4L_CAM_CMAKE_INSTALL_DIR})
endif()

configure_file(packaging/v4l-cam-core.pc.in
    ${CMAKE_CURRENT_BINARY_DIR}/v4l-cam-core.pc @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/v4l-cam-core.pc
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/pkgconfig)

if(V4L_CAM_BUILD_WIDGETS)
    configure_file(packaging/v4l-cam-widgets.pc.in
        ${CMAKE_CURRENT_BINARY_DIR}/v4l-cam-widgets.pc @ONLY)
    install(FILES ${CMAKE_CURRENT_BINARY_DIR}/v4l-cam-widgets.pc
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/pkgconfig)
endif()

configure_file(packaging/v4l-cam.pri.in
    ${CMAKE_CURRENT_BINARY_DIR}/v4l-cam.pri @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/v4l-cam.pri
    DESTINATION ${CMAKE_INSTALL_LIBDIR})
