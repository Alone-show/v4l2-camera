#include "v4l/camera/camera_manager.h"

#include "v4l/camera/device_enumerator.h"
#include "v4l/camera/log.h"
#include "v4l/camera/sensor_configurator.h"
#include "v4l/camera/video_source.h"

#include <algorithm>
#include <map>
#include <mutex>
#include <tuple>
#include <utility>

namespace v4l {
namespace camera {
namespace {

using SensorKey = std::tuple<std::string, std::string, int>;

SensorKey sensorKey(const DeviceInfo &device)
{
    return {device.mediaNode, device.sensorEntity, device.sensorPad};
}

// Several video nodes can share one pad. Do not reconfigure it while an
// automatically configured stream is using it.
class SensorUsers
{
public:
    static SensorUsers &instance()
    {
        static SensorUsers users;
        return users;
    }

    bool acquire(const DeviceInfo &device, const std::vector<std::string> &command, Error *error)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        const auto key = sensorKey(device);
        const auto it = m_active.find(key);
        if (it != m_active.end()) {
            if (it->second.command != command) {
                *error = {ErrorCode::FormatUnsupported,
                          "Upstream pad already in use with a different format: "
                              + device.sensorEntity + ":" + std::to_string(device.sensorPad)};
                return false;
            }
            ++it->second.users;
            return true;
        }
        if (!SensorConfigurator::execute(command, error)) {
            return false;
        }
        m_active.emplace(key, Entry{command, 1});
        return true;
    }

    void release(const DeviceInfo &device)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        const auto it = m_active.find(sensorKey(device));
        if (--it->second.users == 0) {
            m_active.erase(it);
        }
    }

private:
    struct Entry {
        std::vector<std::string> command;
        int users;
    };
    std::mutex m_mutex;
    std::map<SensorKey, Entry> m_active;
};

} // namespace

class V4L_CAM_HIDDEN CameraManager::Impl
{
public:
    Impl(int deviceIndex, const std::vector<DeviceInfo> &devices)
        : index(deviceIndex)
        , device(index >= 0 && static_cast<std::size_t>(index) < devices.size()
                     ? devices[static_cast<std::size_t>(index)] : DeviceInfo{})
        , sensors(SensorUsers::instance())
    {
        source.setErrorCallback([this](const Error &error) { reportError(error); });
    }

    bool start(const Config &config)
    {
        std::lock_guard<std::mutex> lifecycleLock(lifecycleMutex);
        if (source.isRunning()) {
            return true;
        }
        stopSource();
        {
            std::lock_guard<std::mutex> lock(stateMutex);
            state = ChannelState::Starting;
            lastError.clear();
            useSourceStats = false;
        }
        if (index < 0 || !config.capture.isValid()) {
            return fail({ErrorCode::InvalidArgument,
                         "Invalid camera index or capture configuration"});
        }
        if (device.videoNode.empty()) {
            return fail({ErrorCode::DeviceNotFound,
                         "No capture device at index " + std::to_string(index)});
        }

        if (config.configureSensorFormat) {
            const auto command =
                SensorConfigurator::buildCommand(device, config.capture.width, config.capture.height);
            if (!command.empty()) {
                Error error;
                if (!sensors.acquire(device, command, &error)) {
                    return fail(error);
                }
                sensorAcquired = true;
            }
        }
        if (!source.start(device.videoNode, config.capture)) {
            releaseSensor();
            return false;
        }

        std::lock_guard<std::mutex> lock(stateMutex);
        useSourceStats = true;
        if (state == ChannelState::Starting) {
            state = ChannelState::Streaming;
        }
        return true;
    }

    void stop()
    {
        std::lock_guard<std::mutex> lifecycleLock(lifecycleMutex);
        stopSource();
        std::lock_guard<std::mutex> lock(stateMutex);
        state = ChannelState::Stopped;
    }

    ChannelStats stats() const
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        ChannelStats result = useSourceStats ? source.stats() : ChannelStats{};
        result.channel = index;
        result.state = state;
        result.lastError = lastError;
        return result;
    }

    void setErrorCallback(ErrorCallback callback)
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        errorCallback = std::move(callback);
    }

    const int index;
    const DeviceInfo device;
    VideoSource source;

private:
    void stopSource()
    {
        source.stop();
        releaseSensor();
    }

    void releaseSensor()
    {
        if (sensorAcquired) {
            sensors.release(device);
            sensorAcquired = false;
        }
    }

    bool fail(const Error &error)
    {
        logMessage(LogLevel::Error, error.message);
        reportError(error);
        return false;
    }

    void reportError(const Error &error)
    {
        ErrorCallback callback;
        {
            std::lock_guard<std::mutex> lock(stateMutex);
            state = ChannelState::Error;
            lastError = error;
            callback = errorCallback;
        }
        if (callback) {
            callback(error);
        }
    }

    SensorUsers &sensors;
    bool sensorAcquired = false;
    std::mutex lifecycleMutex;
    mutable std::mutex stateMutex;
    ChannelState state = ChannelState::Idle;
    bool useSourceStats = false;
    Error lastError;
    ErrorCallback errorCallback;
};

CameraManager::CameraManager(int index)
    : CameraManager(index, index >= 0 ? devices() : std::vector<DeviceInfo>{})
{
}

CameraManager::CameraManager(int index, const std::vector<DeviceInfo> &devices)
    : m_impl(std::make_unique<Impl>(index, devices))
{
}

CameraManager::~CameraManager()
{
    stop();
}

std::vector<DeviceInfo> CameraManager::devices(const std::vector<std::string> &paths)
{
    auto discovered = DeviceEnumerator::enumerate();
    if (paths.empty()) {
        discovered.erase(std::remove_if(discovered.begin(), discovered.end(),
                                       [](const DeviceInfo &device) { return !device.isUsable(); }),
                         discovered.end());
        return discovered;
    }

    std::vector<DeviceInfo> selected;
    selected.reserve(paths.size());
    for (const std::string &path : paths) {
        const auto it = std::find_if(discovered.begin(), discovered.end(),
                                    [&path](const DeviceInfo &device) {
                                        return device.videoNode == path;
                                    });
        DeviceInfo device;
        if (it != discovered.end()) {
            device = *it;
        } else {
            device.videoNode = path;
        }
        selected.push_back(std::move(device));
    }
    return selected;
}

int CameraManager::index() const noexcept
{
    return m_impl->index;
}

const DeviceInfo &CameraManager::device() const noexcept
{
    return m_impl->device;
}

bool CameraManager::start()
{
    return start(Config{});
}

bool CameraManager::start(const Config &config)
{
    return m_impl->start(config);
}

void CameraManager::stop()
{
    m_impl->stop();
}

bool CameraManager::isRunning() const noexcept
{
    return m_impl->source.isRunning();
}

ChannelStats CameraManager::stats() const
{
    return m_impl->stats();
}

void CameraManager::setFrameCallback(FrameCallback callback)
{
    m_impl->source.setFrameCallback(std::move(callback));
}

void CameraManager::setErrorCallback(ErrorCallback callback)
{
    m_impl->setErrorCallback(std::move(callback));
}

} // namespace camera
} // namespace v4l
