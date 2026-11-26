# Qt 5 loads the application's main() from an ABI-suffixed native library.
set_target_properties(CPMediaCameraPreview PROPERTIES
    SUFFIX "_${ANDROID_ABI}.so"
)

set(CPMEDIA_APK_DIR "${CMAKE_CURRENT_BINARY_DIR}/preview-apk")
set(CPMEDIA_QT_ANDROID_ROOT "${Qt5Core_DIR}/../../..")
get_filename_component(CPMEDIA_QT_ANDROID_ROOT "${CPMEDIA_QT_ANDROID_ROOT}" ABSOLUTE)
if(NOT ANDROID_SDK AND DEFINED ENV{ANDROID_SDK_ROOT})
    set(ANDROID_SDK "$ENV{ANDROID_SDK_ROOT}")
endif()
if(NOT ANDROID_SDK)
    get_filename_component(ANDROID_SDK "${ANDROID_NDK}/../.." ABSOLUTE)
endif()

set(CPMEDIA_ANDROID_TRIPLE "${ANDROID_SYSROOT_${ANDROID_ABI}}")
if(NOT CPMEDIA_ANDROID_TRIPLE)
    message(FATAL_ERROR "No Android sysroot triple for ${ANDROID_ABI}")
endif()
set(CPMEDIA_ANDROID_PACKAGE "${CPMEDIA_APK_DIR}/package")
configure_file("${CMAKE_CURRENT_LIST_DIR}/../examples/preview-app/android/build.gradle"
               "${CPMEDIA_ANDROID_PACKAGE}/build.gradle" COPYONLY)
configure_file("${CMAKE_CURRENT_LIST_DIR}/../examples/preview-app/android/gradle-wrapper.properties"
               "${CPMEDIA_ANDROID_PACKAGE}/gradle/wrapper/gradle-wrapper.properties" COPYONLY)
configure_file("${CMAKE_CURRENT_LIST_DIR}/android-preview.json.in"
               "${CPMEDIA_APK_DIR}/deployment.json" @ONLY)
set(package_dir "${CPMEDIA_APK_DIR}/android-build")
set(abi_dir "${package_dir}/libs/${ANDROID_ABI}")
set(copy_sdk_libraries)
if(BUILD_SHARED_LIBS)
    list(APPEND copy_sdk_libraries
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "$<TARGET_FILE:cpmedia-camera-core>" "$<TARGET_FILE:cpmedia-camera-widgets>"
                "${abi_dir}"
    )
endif()

add_custom_target(CPMediaCameraPreview_apk
    COMMAND ${CMAKE_COMMAND} -E make_directory "${abi_dir}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:CPMediaCameraPreview>" "${abi_dir}"
    ${copy_sdk_libraries}
    COMMAND "${CPMEDIA_QT_ANDROID_ROOT}/bin/androiddeployqt"
            --input "${CPMEDIA_APK_DIR}/deployment.json"
            --output "${package_dir}" --android-platform android-31
            --apk "${CPMEDIA_APK_DIR}/CPMediaCameraPreview-debug.apk"
    DEPENDS CPMediaCameraPreview
    COMMENT "Packaging CPMediaCameraPreview debug APK (${ANDROID_ABI})"
    USES_TERMINAL
    VERBATIM
)
