#include "cpmedia/camera/camera_session.h"
#include "cpmedia/camera/types.h"
#include "cpmedia/camera/version.h"

#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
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
        "CPMedia camera headless capture (SDK %s)\n"
        "Usage: %s [--device <path>]... [--resolution 720|1080] [--frames <count>]\n"
        "  --device, --devices <paths>  Capture node override (repeat or comma separated)\n"
        "  --resolution <720|1080>      Sensor resolution (default 720)\n"
        "  --frames <count>             Frames required on every channel (default 30)\n"
        "Exit codes: 0 success, 2 timeout, 1 bad arguments.\n",
        cpmedia::camera::versionString(), program);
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

    cpmedia::camera::CameraSession session;
    cpmedia::camera::CameraSession::Config config;
    config.channelCount = 8;
    config.deviceOverride = options.devices;
    config.width = options.width;
    config.height = options.height;
    config.bufferMode = cpmedia::camera::BufferMode::Auto;
    session.setConfig(config);

    session.setStateCallback([](int channel, cpmedia::camera::ChannelState state,
                                const cpmedia::camera::Error &error) {
        if (state == cpmedia::camera::ChannelState::Error && !error.message.empty()) {
            std::fprintf(stderr, "channel %d: %s\n", channel, error.message.c_str());
        }
    });

    const bool started = session.start();
    std::printf("TEST_START n=%d %dx%d running=%d\n", session.assignedChannelCount(),
                options.width, options.height, started ? 1 : 0);
    std::fflush(stdout);

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
    bool success = false;
    while (!g_stop.load() && std::chrono::steady_clock::now() < deadline) {
        if (session.minFramesCaptured() >= options.frames) {
            success = true;
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }

    if (success) {
        for (int channel = 0; channel < session.channelCount(); ++channel) {
            const std::string device = session.channelDevice(channel);
            if (device.empty()) {
                continue;
            }
            std::printf("TEST_OK ch=%d dev=%s frames=%d\n", channel, device.c_str(),
                        session.stats(channel).frames);
        }
        std::printf("TEST_OK channels=%d frames_each=%d res=%dx%d size=%d\n",
                    session.assignedChannelCount(), session.minFramesCaptured(), options.width,
                    options.height, options.width * options.height * 3 / 2);
        session.stop();
        return 0;
    }

    for (int channel = 0; channel < session.channelCount(); ++channel) {
        const std::string device = session.channelDevice(channel);
        if (device.empty()) {
            continue;
        }
        std::printf("TEST_TIMEOUT ch=%d dev=%s frames=%d\n", channel, device.c_str(),
                    session.stats(channel).frames);
    }
    std::fprintf(stderr, "TEST_TIMEOUT\n");
    session.stop();
    return 2;
}
