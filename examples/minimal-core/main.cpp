#include "v4l/camera/camera_manager.h"
#include "v4l/camera/version.h"

#include <atomic>
#include <charconv>
#include <chrono>
#include <cstdio>
#include <string_view>
#include <thread>

int main(int argc, char **argv)
{
    std::printf("v4l-cam SDK %s\n", v4l::camera::versionString());

    int index = 0;
    bool validArguments = argc <= 2;
    if (argc == 2) {
        const std::string_view value(argv[1]);
        const auto end = value.data() + value.size();
        const auto result = std::from_chars(value.data(), end, index);
        validArguments = result.ec == std::errc{} && result.ptr == end && index >= 0;
    }
    if (!validArguments) {
        std::fprintf(stderr, "Usage: %s [zero-based-camera-index]\n", argv[0]);
        return 1;
    }

    const auto devices = v4l::camera::CameraManager::devices();
    std::printf("discovered %zu usable video node(s)\n", devices.size());
    for (std::size_t i = 0; i < devices.size(); ++i) {
        const auto &device = devices[i];
        std::printf("  %zu: %s sensor=%s pad=%d\n", i, device.videoNode.c_str(),
                    device.sensorEntity.c_str(), device.sensorPad);
    }

    std::atomic_int frames{0};
    v4l::camera::CameraManager camera(index, devices);
    camera.setFrameCallback([&frames](v4l::camera::Frame) {
        frames.fetch_add(1);
    });
    camera.setErrorCallback([index](const v4l::camera::Error &error) {
        std::fprintf(stderr, "camera %d: %s\n", index, error.message.c_str());
    });

    if (!camera.start()) {
        return 1;
    }

    std::printf("streaming %s, waiting for frames...\n", camera.device().videoNode.c_str());
    while (frames.load() < 30) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        if (!camera.isRunning()) {
            std::fprintf(stderr, "capture stopped unexpectedly\n");
            return 1;
        }
    }

    const auto stats = camera.stats();
    std::printf("captured %d frames (zero_copy=%d, dropped=%d)\n", frames.load(),
                stats.zeroCopy ? 1 : 0, stats.dropped);
    camera.stop();
    return 0;
}
