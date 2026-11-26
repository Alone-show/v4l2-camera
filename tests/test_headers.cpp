// Compile-only check: the public core headers must build in a plain C++17
// translation unit and must not require Qt.

#include "cpmedia/camera/camera_session.h"
#include "cpmedia/camera/device_enumerator.h"
#include "cpmedia/camera/frame.h"
#include "cpmedia/camera/log.h"
#include "cpmedia/camera/sensor_configurator.h"
#include "cpmedia/camera/types.h"
#include "cpmedia/camera/version.h"
#include "cpmedia/camera/video_source.h"

#include <cstdio>
#include <cstring>
#include <string>

int main()
{
    if (std::strcmp(cpmedia::camera::versionString(), CPMEDIA_CAMERA_VERSION_STRING) != 0) {
        std::fprintf(stderr, "version string mismatch\n");
        return 1;
    }
    if (std::string(cpmedia::camera::toString(cpmedia::camera::ChannelState::Streaming))
        != "Streaming") {
        std::fprintf(stderr, "state string mismatch\n");
        return 1;
    }
    if (std::string(cpmedia::camera::toString(cpmedia::camera::ErrorCode::StreamFailed))
        != "StreamFailed") {
        std::fprintf(stderr, "error string mismatch\n");
        return 1;
    }

    cpmedia::camera::CameraSession session;
    cpmedia::camera::CameraSession::Config config;
    config.channelCount = 2;
    if (!config.isValid()) {
        std::fprintf(stderr, "default config should be valid\n");
        return 1;
    }
    config.channelCount = 0;
    if (config.isValid()) {
        std::fprintf(stderr, "zero channels should be invalid\n");
        return 1;
    }

    cpmedia::camera::CaptureConfig capture;
    if (!capture.isValid()) {
        std::fprintf(stderr, "default capture config should be valid\n");
        return 1;
    }
    capture.width = 0;
    if (capture.isValid()) {
        std::fprintf(stderr, "zero width should be invalid\n");
        return 1;
    }

    cpmedia::camera::Frame frame;
    if (frame.isValid()) {
        std::fprintf(stderr, "default frame should be invalid\n");
        return 1;
    }

    cpmedia::camera::setLogSink(nullptr);

    std::printf("header tests passed\n");
    return 0;
}
