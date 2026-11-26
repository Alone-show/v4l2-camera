#include "cpmedia/camera/camera_session.h"

#include "cpmedia/camera/device_enumerator.h"
#include "cpmedia/camera/log.h"
#include "cpmedia/camera/sensor_configurator.h"
#include "cpmedia/camera/video_source.h"

#include <algorithm>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace cpmedia {
namespace camera {

struct CPMEDIA_CAMERA_HIDDEN CameraSession::Impl {
    mutable std::mutex lifecycleMutex;
    mutable std::mutex mutex;

    Config config;
    std::vector<DeviceInfo> discovered;
    std::vector<DeviceInfo> assigned;
    std::vector<ChannelState> states;
    std::vector<Error> errors;
    std::vector<std::unique_ptr<VideoSource>> sources;
    bool running = false;

    FrameCallback frameCallback;
    StateCallback stateCallback;

    void ensureDiscoveredLocked()
    {
        if (discovered.empty()) {
            discovered = DeviceEnumerator::enumerate();
        }
    }

    void assignLocked()
    {
        const int count = config.channelCount > 0 ? config.channelCount : 1;
        assigned.assign(static_cast<std::size_t>(count), DeviceInfo());
        states.assign(static_cast<std::size_t>(count), ChannelState::Idle);
        errors.assign(static_cast<std::size_t>(count), Error());

        int channel = 0;
        if (!config.deviceOverride.empty()) {
            for (const std::string &path : config.deviceOverride) {
                if (channel >= count) {
                    break;
                }
                DeviceInfo info;
                const auto it = std::find_if(discovered.begin(), discovered.end(),
                                             [&path](const DeviceInfo &candidate) {
                                                 return candidate.videoNode == path;
                                             });
                if (it != discovered.end()) {
                    info = *it;
                } else {
                    info.videoNode = path;
                }
                assigned[static_cast<std::size_t>(channel++)] = std::move(info);
            }
            return;
        }

        for (const DeviceInfo &info : discovered) {
            if (!info.isUsable()) {
                continue;
            }
            if (channel >= count) {
                break;
            }
            assigned[static_cast<std::size_t>(channel++)] = info;
        }
    }

    void ensureAssignedLocked()
    {
        const bool discoveredNow = discovered.empty();
        ensureDiscoveredLocked();
        if (discoveredNow
            || assigned.size() != static_cast<std::size_t>(config.channelCount)) {
            assignLocked();
        }
    }

    void notifyState(int channel, ChannelState state, const Error &error)
    {
        StateCallback callback;
        {
            std::lock_guard<std::mutex> lock(mutex);
            if (channel >= 0 && channel < static_cast<int>(states.size())) {
                states[static_cast<std::size_t>(channel)] = state;
                errors[static_cast<std::size_t>(channel)] = error;
            }
            callback = stateCallback;
        }
        if (callback) {
            callback(channel, state, error);
        }
    }

    void notifyFrame(int channel, Frame frame)
    {
        FrameCallback callback;
        {
            std::lock_guard<std::mutex> lock(mutex);
            callback = frameCallback;
        }
        if (callback) {
            callback(channel, std::move(frame));
        }
    }

    void stopSources(std::vector<std::unique_ptr<VideoSource>> *sourcesToStop,
                     std::vector<int> *channels)
    {
        {
            std::lock_guard<std::mutex> lock(mutex);
            running = false;
            for (std::size_t i = 0; i < states.size(); ++i) {
                if (states[i] != ChannelState::Error) {
                    states[i] = ChannelState::Stopped;
                }
            }
            channels->clear();
            for (std::size_t i = 0; i < sources.size(); ++i) {
                if (sources[i]) {
                    channels->push_back(static_cast<int>(i));
                }
            }
            sourcesToStop->swap(sources);
        }

        for (std::unique_ptr<VideoSource> &source : *sourcesToStop) {
            if (source) {
                source->stop();
            }
        }
    }

    bool startLocked();
};

bool CameraSession::Impl::startLocked()
{
    Config snapshot;
    std::vector<DeviceInfo> targets;
    Error setupError;

    {
        std::lock_guard<std::mutex> lock(mutex);
        if (running) {
            return true;
        }

        ensureAssignedLocked();
        snapshot = config;
        if (!snapshot.isValid()) {
            setupError = {ErrorCode::InvalidArgument, "Invalid session configuration"};
        } else {
            bool anyAssigned = false;
            for (const DeviceInfo &info : assigned) {
                if (!info.videoNode.empty()) {
                    anyAssigned = true;
                    break;
                }
            }
            if (!anyAssigned) {
                setupError = {ErrorCode::DeviceNotFound, "No capture devices found"};
            }
        }

        if (setupError.isError()) {
            for (std::size_t i = 0; i < states.size(); ++i) {
                states[i] = ChannelState::Error;
                errors[i] = setupError;
            }
        } else {
            targets = assigned;
            sources.clear();
            sources.resize(static_cast<std::size_t>(snapshot.channelCount));
            for (std::size_t i = 0; i < states.size(); ++i) {
                states[i] = assigned[i].videoNode.empty() ? ChannelState::Idle
                                                          : ChannelState::Starting;
                errors[i].clear();
            }
        }
    }

    if (setupError.isError()) {
        notifyState(-1, ChannelState::Error, setupError);
        return false;
    }

    if (snapshot.configureSensorFormat) {
        Error error;
        if (!SensorConfigurator::apply(targets, snapshot.width, snapshot.height, &error)) {
            StateCallback callback;
            {
                std::lock_guard<std::mutex> lock(mutex);
                for (std::size_t i = 0; i < states.size(); ++i) {
                    states[i] = ChannelState::Error;
                    errors[i] = error;
                }
                running = false;
                callback = stateCallback;
            }
            if (callback) {
                callback(-1, ChannelState::Error, error);
            }
            return false;
        }
    }

    int started = 0;
    for (int channel = 0; channel < static_cast<int>(targets.size()); ++channel) {
        const DeviceInfo &info = targets[static_cast<std::size_t>(channel)];
        if (info.videoNode.empty()) {
            continue;
        }

        auto source = std::make_unique<VideoSource>();
        source->setFrameCallback([this, channel](Frame frame) {
            notifyFrame(channel, std::move(frame));
        });
        source->setErrorCallback([this, channel](const Error &error) {
            notifyState(channel, ChannelState::Error, error);
        });

        CaptureConfig capture;
        capture.width = snapshot.width;
        capture.height = snapshot.height;
        capture.bufferMode = snapshot.bufferMode;
        capture.bufferCount = snapshot.bufferCount;

        const bool ok = source->start(info.videoNode, capture);
        {
            std::lock_guard<std::mutex> lock(mutex);
            sources[static_cast<std::size_t>(channel)] = std::move(source);
        }

        if (ok) {
            ++started;
            notifyState(channel, ChannelState::Streaming, Error());
        }
    }

    {
        std::lock_guard<std::mutex> lock(mutex);
        running = started > 0;
    }

    if (started == 0) {
        notifyState(-1, ChannelState::Error,
                    {ErrorCode::StreamFailed, "No channel could be started"});
        return false;
    }

    return true;
}

CameraSession::CameraSession()
    : m_impl(new Impl)
{
}

CameraSession::~CameraSession()
{
    std::lock_guard<std::mutex> lock(m_impl->lifecycleMutex);
    std::vector<std::unique_ptr<VideoSource>> toStop;
    std::vector<int> channels;
    m_impl->stopSources(&toStop, &channels);
    toStop.clear();
}

void CameraSession::setConfig(const Config &config)
{
    std::lock_guard<std::mutex> lifecycle(m_impl->lifecycleMutex);
    std::lock_guard<std::mutex> lock(m_impl->mutex);
    m_impl->config = config;
    if (m_impl->config.channelCount < 1) {
        m_impl->config.channelCount = 1;
    }
    if (!m_impl->running) {
        m_impl->assigned.clear();
        m_impl->assignLocked();
    }
}

CameraSession::Config CameraSession::config() const
{
    std::lock_guard<std::mutex> lock(m_impl->mutex);
    return m_impl->config;
}

void CameraSession::refreshDevices()
{
    std::vector<DeviceInfo> found = DeviceEnumerator::enumerate();

    std::lock_guard<std::mutex> lifecycle(m_impl->lifecycleMutex);
    std::lock_guard<std::mutex> lock(m_impl->mutex);
    m_impl->discovered = std::move(found);
    if (!m_impl->running) {
        m_impl->assignLocked();
    }
}

std::vector<DeviceInfo> CameraSession::devices() const
{
    std::lock_guard<std::mutex> lock(m_impl->mutex);
    m_impl->ensureAssignedLocked();
    return m_impl->discovered;
}

bool CameraSession::start()
{
    std::lock_guard<std::mutex> lifecycle(m_impl->lifecycleMutex);
    return m_impl->startLocked();
}

void CameraSession::stop()
{
    std::lock_guard<std::mutex> lifecycle(m_impl->lifecycleMutex);
    std::vector<std::unique_ptr<VideoSource>> toStop;
    std::vector<int> channels;
    m_impl->stopSources(&toStop, &channels);
    toStop.clear();

    for (const int channel : channels) {
        m_impl->notifyState(channel, ChannelState::Stopped, Error());
    }
}

bool CameraSession::isRunning() const
{
    std::lock_guard<std::mutex> lock(m_impl->mutex);
    return m_impl->running;
}

bool CameraSession::setResolution(int width, int height)
{
    if (width <= 0 || height <= 0) {
        return false;
    }

    std::lock_guard<std::mutex> lifecycle(m_impl->lifecycleMutex);
    bool wasRunning = false;
    {
        std::lock_guard<std::mutex> lock(m_impl->mutex);
        if (m_impl->config.width == width && m_impl->config.height == height) {
            return true;
        }
        m_impl->config.width = width;
        m_impl->config.height = height;
        wasRunning = m_impl->running;
    }

    if (!wasRunning) {
        return true;
    }

    std::vector<std::unique_ptr<VideoSource>> toStop;
    std::vector<int> channels;
    m_impl->stopSources(&toStop, &channels);
    toStop.clear();
    return m_impl->startLocked();
}

int CameraSession::channelCount() const
{
    std::lock_guard<std::mutex> lock(m_impl->mutex);
    return m_impl->config.channelCount;
}

int CameraSession::assignedChannelCount() const
{
    std::lock_guard<std::mutex> lock(m_impl->mutex);
    int count = 0;
    for (const DeviceInfo &info : m_impl->assigned) {
        if (!info.videoNode.empty()) {
            ++count;
        }
    }
    return count;
}

std::string CameraSession::channelDevice(int channel) const
{
    std::lock_guard<std::mutex> lock(m_impl->mutex);
    m_impl->ensureAssignedLocked();
    if (channel < 0 || channel >= static_cast<int>(m_impl->assigned.size())) {
        return std::string();
    }
    return m_impl->assigned[static_cast<std::size_t>(channel)].videoNode;
}

ChannelStats CameraSession::stats(int channel) const
{
    std::lock_guard<std::mutex> lock(m_impl->mutex);
    if (channel < 0 || channel >= static_cast<int>(m_impl->states.size())) {
        return ChannelStats();
    }

    ChannelStats result;
    result.channel = channel;
    result.state = m_impl->states[static_cast<std::size_t>(channel)];
    result.lastError = m_impl->errors[static_cast<std::size_t>(channel)];
    if (channel < static_cast<int>(m_impl->sources.size()) && m_impl->sources[channel]) {
        const ChannelStats source = m_impl->sources[static_cast<std::size_t>(channel)]->stats();
        result.frames = source.frames;
        result.dropped = source.dropped;
        result.width = source.width;
        result.height = source.height;
        result.zeroCopy = source.zeroCopy;
    }
    return result;
}

int CameraSession::minFramesCaptured() const
{
    std::lock_guard<std::mutex> lock(m_impl->mutex);
    int minimum = -1;
    for (std::size_t i = 0; i < m_impl->assigned.size(); ++i) {
        if (m_impl->assigned[i].videoNode.empty()) {
            continue;
        }
        const int frames = (i < m_impl->sources.size() && m_impl->sources[i])
            ? m_impl->sources[i]->stats().frames
            : 0;
        if (minimum < 0 || frames < minimum) {
            minimum = frames;
        }
    }
    return minimum < 0 ? 0 : minimum;
}

void CameraSession::setFrameCallback(FrameCallback callback)
{
    std::lock_guard<std::mutex> lock(m_impl->mutex);
    m_impl->frameCallback = std::move(callback);
}

void CameraSession::setStateCallback(StateCallback callback)
{
    std::lock_guard<std::mutex> lock(m_impl->mutex);
    m_impl->stateCallback = std::move(callback);
}

} // namespace camera
} // namespace cpmedia
