// Compile-only check: the public core headers must build in a plain C++17
// translation unit and must not require Qt.

#include "v4l/camera/camera_manager.h"
#include "v4l/camera/device_enumerator.h"
#include "v4l/camera/frame.h"
#include "v4l/camera/log.h"
#include "v4l/camera/sensor_configurator.h"
#include "v4l/camera/types.h"
#include "v4l/camera/version.h"
#include "v4l/camera/video_source.h"

#include <cstdio>
#include <cstring>
#include <string>

int main()
{
    if (std::strcmp(v4l::camera::versionString(), V4L_CAM_VERSION_STRING) != 0) {
        std::fprintf(stderr, "version string mismatch\n");
        return 1;
    }
    if (std::string(v4l::camera::toString(v4l::camera::ChannelState::Streaming))
        != "Streaming") {
        std::fprintf(stderr, "state string mismatch\n");
        return 1;
    }
    if (std::string(v4l::camera::toString(v4l::camera::ErrorCode::StreamFailed))
        != "StreamFailed") {
        std::fprintf(stderr, "error string mismatch\n");
        return 1;
    }

    v4l::camera::CameraManager::Config config;
    if (!config.capture.isValid() || !config.configureSensorFormat) {
        std::fprintf(stderr, "unexpected camera defaults\n");
        return 1;
    }

    v4l::camera::CaptureConfig capture;
    if (!capture.isValid()) {
        std::fprintf(stderr, "default capture config should be valid\n");
        return 1;
    }
    capture.width = 0;
    if (capture.isValid()) {
        std::fprintf(stderr, "zero width should be invalid\n");
        return 1;
    }

    v4l::camera::Frame frame;
    if (frame.isValid()) {
        std::fprintf(stderr, "default frame should be invalid\n");
        return 1;
    }

    v4l::camera::setLogSink(nullptr);

    std::printf("header tests passed\n");
    return 0;
}
