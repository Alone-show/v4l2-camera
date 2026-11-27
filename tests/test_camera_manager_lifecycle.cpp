#include "v4l/camera/camera_manager.h"
#include "v4l/camera/device_enumerator.h"
#include "v4l/camera/log.h"
#include "v4l/camera/sensor_configurator.h"
#include "v4l/camera/video_source.h"

#include <cstdio>
#include <utility>

namespace v4l {
namespace camera {
namespace {

// Eight streams with distinct capture nodes but a shared upstream format.
std::vector<DeviceInfo> testDevices()
{
    std::vector<DeviceInfo> devices;
    for (int i = 0; i < 8; ++i) {
        DeviceInfo device;
        device.videoNode = "/dev/video" + std::to_string(2 * i);
        device.mediaNode = "/dev/media0";
        device.sensorEntity = "test sensor";
        device.sensorPad = 0;
        device.captureEnabled = true;
        devices.push_back(std::move(device));
    }
    return devices;
}

int sensorConfigurations = 0;
std::vector<std::string> startedPaths;

} // namespace

namespace detail {
struct VideoSourceImpl {
    bool running = false;
    int width = 0;
};
} // namespace detail

// Simulate only the hardware-facing calls. The manager, its device selection
// and its shared-pad coordination are the production implementation.
std::vector<DeviceInfo> DeviceEnumerator::enumerate() { return testDevices(); }

std::vector<std::string> SensorConfigurator::buildCommand(const DeviceInfo &, int width, int height)
{
    return {std::to_string(width), std::to_string(height)};
}

bool SensorConfigurator::execute(const std::vector<std::string> &, Error *)
{
    ++sensorConfigurations;
    return true;
}

void logMessage(LogLevel, const std::string &) {}

VideoSource::VideoSource() : m_impl(std::make_shared<detail::VideoSourceImpl>()) {}
VideoSource::~VideoSource() = default;

bool VideoSource::start(const std::string &path, const CaptureConfig &config)
{
    startedPaths.push_back(path);
    m_impl->width = config.width;
    m_impl->running = true;
    return true;
}

void VideoSource::stop() { m_impl->running = false; }
bool VideoSource::isRunning() const noexcept { return m_impl->running; }
void VideoSource::setFrameCallback(FrameCallback) {}
void VideoSource::setErrorCallback(ErrorCallback) {}

ChannelStats VideoSource::stats() const
{
    ChannelStats stats;
    stats.width = m_impl->width;
    return stats;
}

} // namespace camera
} // namespace v4l

int main()
{
    using namespace v4l::camera;
    CameraManager eighth(7);
    CameraManager first(0);
    if (eighth.device().videoNode != "/dev/video14" || !eighth.start() || first.isRunning()
        || startedPaths != std::vector<std::string>{"/dev/video14"}) {
        std::fprintf(stderr, "FAIL: index 7 should start only the eighth discovered node\n");
        return 1;
    }

    CameraManager::Config differentFormat;
    differentFormat.capture.width = 1920;
    differentFormat.capture.height = 1080;
    if (first.start(differentFormat)
        || first.stats().lastError.code != ErrorCode::FormatUnsupported
        || startedPaths.size() != 1 || !eighth.isRunning() || sensorConfigurations != 1) {
        std::fprintf(stderr, "FAIL: conflicting format should leave the active stream alone\n");
        return 1;
    }
    if (!first.start() || !eighth.isRunning() || sensorConfigurations != 1) {
        std::fprintf(stderr, "FAIL: a compatible stream should share the existing pad format\n");
        return 1;
    }

    eighth.stop();
    if (eighth.isRunning() || !first.isRunning() || eighth.start(differentFormat)) {
        std::fprintf(stderr, "FAIL: stopping the eighth stream should not release the first\n");
        return 1;
    }
    first.stop();
    if (!eighth.start(differentFormat) || eighth.stats().width != 1920 || sensorConfigurations != 2
        || first.isRunning()) {
        std::fprintf(stderr, "FAIL: the pad can be reconfigured after its last stream stops\n");
        return 1;
    }
    return 0;
}
