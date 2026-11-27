#include "v4l/camera/camera_manager.h"
#include "v4l/camera/sensor_configurator.h"
#include "v4l/camera/version.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {

std::atomic_bool g_stop{false};

void onSignal(int)
{
    g_stop.store(true);
}

struct Options {
    std::vector<std::string> devices;
    int width = 1280;
    int height = 720;
    int frames = 30;
    bool help = false;
};

void printUsage(const char *program)
{
    std::printf(
        "V4lCam camera headless capture (SDK %s)\n"
        "Usage: %s [--device <path>]... [--resolution 720|1080] [--frames <count>]\n"
        "  --device, --devices <paths>  Capture node override (repeat or comma separated)\n"
        "  --resolution <720|1080>      Sensor resolution (default 720)\n"
        "  --frames <count>             Frames required on every channel (default 30)\n"
        "Exit codes: 0 success, 2 timeout, 1 bad arguments.\n",
        v4l::camera::versionString(), program);
}

bool parseOptions(int argc, char **argv, Options *options)
{
    for (int i = 1; i < argc; ++i) {
        const std::string argument = argv[i];
        if (argument == "--help" || argument == "-h") {
            options->help = true;
            return true;
        }
        if (argument == "--device" || argument == "--devices") {
            if (i + 1 >= argc) {
                std::fprintf(stderr, "Missing value for %s\n", argument.c_str());
                return false;
            }
            std::string list = argv[++i];
            std::size_t start = 0;
            while (start <= list.size()) {
                const std::size_t comma = list.find(',', start);
                std::string value = list.substr(start, comma == std::string::npos
                                                           ? std::string::npos
                                                           : comma - start);
                if (!value.empty()) {
                    options->devices.push_back(value);
                }
                if (comma == std::string::npos) {
                    break;
                }
                start = comma + 1;
            }
            continue;
        }
        if (argument == "--resolution") {
            if (i + 1 >= argc) {
                std::fprintf(stderr, "Missing value for --resolution\n");
                return false;
            }
            const std::string value = argv[++i];
            if (value == "720") {
                options->width = 1280;
                options->height = 720;
            } else if (value == "1080") {
                options->width = 1920;
                options->height = 1080;
            } else {
                std::fprintf(stderr, "Invalid --resolution '%s' (expected 720 or 1080).\n",
                             value.c_str());
                return false;
            }
            continue;
        }
        if (argument == "--frames") {
            if (i + 1 >= argc) {
                std::fprintf(stderr, "Missing value for --frames\n");
                return false;
            }
            char *end = nullptr;
            const long value = std::strtol(argv[++i], &end, 10);
            if (end == nullptr || *end != '\0' || value <= 0) {
                std::fprintf(stderr, "Invalid --frames value.\n");
                return false;
            }
            options->frames = static_cast<int>(value);
            continue;
        }

        std::fprintf(stderr, "Unknown option '%s'\n", argument.c_str());
        return false;
    }
    return true;
}

} // namespace

int main(int argc, char **argv)
{
    Options options;
    if (!parseOptions(argc, argv, &options)) {
        printUsage(argv[0]);
        return 1;
    }
    if (options.help) {
        printUsage(argv[0]);
        return 0;
    }

    std::signal(SIGINT, onSignal);
    std::signal(SIGTERM, onSignal);

    using v4l::camera::CameraManager;
    CameraManager::Config config;
    config.capture.width = options.width;
    config.capture.height = options.height;
    auto devices = CameraManager::devices(options.devices);
    devices.resize(std::min(devices.size(), std::size_t{8}));
    const int count = static_cast<int>(devices.size());
    // Some decoders reject changes to any pad once one of their outputs
    // is streaming. Set all selected pads before opening the first stream.
    v4l::camera::Error setupError;
    const bool configured =
        v4l::camera::SensorConfigurator::apply(devices, options.width, options.height, &setupError);
    if (!configured) {
        std::fprintf(stderr, "%s\n", setupError.message.c_str());
    }
    config.configureSensorFormat = false;
    std::vector<std::unique_ptr<CameraManager>> cameras;
    bool started = false;
    for (int channel = 0; channel < count; ++channel) {
        auto camera = std::make_unique<CameraManager>(channel, devices);
        camera->setErrorCallback([channel](const v4l::camera::Error &error) {
            std::fprintf(stderr, "channel %d: %s\n", channel, error.message.c_str());
        });
        if (configured && camera->start(config)) {
            started = true;
        }
        cameras.push_back(std::move(camera));
    }

    std::printf("TEST_START n=%d %dx%d running=%d\n", count, options.width, options.height,
                started ? 1 : 0);
    std::fflush(stdout);

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
    bool success = false;
    int minFrames = 0;
    while (!g_stop.load() && std::chrono::steady_clock::now() < deadline) {
        if (!cameras.empty()) {
            minFrames = cameras.front()->stats().frames;
            for (const auto &camera : cameras) {
                minFrames = std::min(minFrames, camera->stats().frames);
            }
        }
        if (minFrames >= options.frames) {
            success = true;
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }

    for (const auto &camera : cameras) {
        std::printf("%s ch=%d dev=%s frames=%d\n", success ? "TEST_OK" : "TEST_TIMEOUT",
                    camera->index(), camera->device().videoNode.c_str(), camera->stats().frames);
    }
    if (success) {
        std::printf("TEST_OK channels=%d frames_each=%d res=%dx%d size=%d\n",
                    count, minFrames, options.width, options.height,
                    options.width * options.height * 3 / 2);
        return 0;
    }

    std::fprintf(stderr, "TEST_TIMEOUT\n");
    return 2;
}
