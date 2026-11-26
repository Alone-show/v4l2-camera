#include "cpmedia/camera/camera_session.h"
#include "cpmedia/camera/types.h"
#include "cpmedia/camera/version.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <thread>

int main()
{
    std::printf("cpmedia-camera SDK %s\n", cpmedia::camera::versionString());

    cpmedia::camera::CameraSession session;
    cpmedia::camera::CameraSession::Config config;
    config.channelCount = 1;
    config.width = 1280;
    config.height = 720;
    session.setConfig(config);

    const auto devices = session.devices();
    std::printf("discovered %zu video node(s)\n", devices.size());
    for (const cpmedia::camera::DeviceInfo &device : devices) {
        std::printf("  %s sensor=%s pad=%d usable=%d\n", device.videoNode.c_str(),
                    device.sensorEntity.c_str(), device.sensorPad, device.isUsable() ? 1 : 0);
    }

    std::atomic_int frames{0};
    session.setFrameCallback([&frames](int, cpmedia::camera::Frame frame) {
        frames.fetch_add(1);
        frame.release();
    });
    session.setStateCallback([](int channel, cpmedia::camera::ChannelState state,
                                const cpmedia::camera::Error &error) {
        if (state == cpmedia::camera::ChannelState::Error && !error.message.empty()) {
            std::fprintf(stderr, "channel %d: %s\n", channel, error.message.c_str());
        }
    });

    if (!session.start()) {
        std::fprintf(stderr, "no channel started\n");
        return 1;
    }

    std::printf("streaming %s, waiting for frames...\n", session.channelDevice(0).c_str());
    while (frames.load() < 30) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        if (!session.isRunning()) {
            std::fprintf(stderr, "capture stopped unexpectedly\n");
            return 1;
        }
    }

    std::printf("captured %d frames (zero_copy=%d, dropped=%d)\n", frames.load(),
                session.stats(0).zeroCopy ? 1 : 0, session.stats(0).dropped);
    session.stop();
    return 0;
}
