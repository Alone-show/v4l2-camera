#include "v4l/camera/camera_manager.h"

#include <cstdio>

int main()
{
    using namespace v4l::camera;
    std::vector<DeviceInfo> devices(8);
    devices[0].videoNode = "/missing-first-camera";
    devices[7].videoNode = "/dev/null";
    CameraManager first(0, devices);
    CameraManager eighth(7, devices);
    devices[7].videoNode.clear();
    if (eighth.index() != 7 || eighth.device().videoNode != "/dev/null"
        || first.device().videoNode != "/missing-first-camera") {
        std::fprintf(stderr, "FAIL: camera must bind to its indexed device at construction\n");
        return 1;
    }

    CameraManager::Config config;
    config.configureSensorFormat = false;
    ErrorCode error = ErrorCode::None;
    eighth.setErrorCallback([&error](const Error &value) { error = value.code; });

    if (eighth.start(config) || error != ErrorCode::DeviceCapability
        || eighth.stats().state != ChannelState::Error
        || first.stats().state != ChannelState::Idle) {
        std::fprintf(stderr, "FAIL: starting the eighth camera should only open /dev/null\n");
        return 1;
    }
    eighth.stop();
    if (eighth.stats().state != ChannelState::Stopped || eighth.isRunning()) {
        std::fprintf(stderr, "FAIL: stopping a failed source should leave it stopped\n");
        return 1;
    }

    CameraManager missing(8, devices);
    if (missing.start(config) || missing.stats().lastError.code != ErrorCode::DeviceNotFound) {
        std::fprintf(stderr, "FAIL: out-of-range index should report DeviceNotFound\n");
        return 1;
    }

    CameraManager invalid(-1);
    if (invalid.start() || invalid.stats().lastError.code != ErrorCode::InvalidArgument) {
        std::fprintf(stderr, "FAIL: negative index should report InvalidArgument\n");
        return 1;
    }
    return 0;
}
