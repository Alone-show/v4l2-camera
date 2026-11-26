#ifndef CPMEDIA_CAMERA_SESSION_H
#define CPMEDIA_CAMERA_SESSION_H

#include "cpmedia/camera/export.h"
#include "cpmedia/camera/frame.h"
#include "cpmedia/camera/types.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace cpmedia {
namespace camera {

// Multi-channel capture facade.
//
// The session owns device discovery, channel assignment, sensor format
// configuration and one VideoSource per channel. It replaces the orchestration
// that used to live in the preview application's MainWindow.
//
// Threading contract:
//  - start()/stop()/setResolution()/setConfig()/refreshDevices() are
//    serialized internally and must not be called from a callback.
//  - Frame callbacks run on the channel's capture thread.
//  - State callbacks run on the capture thread, or on the thread that called
//    start()/stop()/setResolution().
//  - Callbacks must not call back into the session.
class CPMEDIA_CAMERA_API CameraSession
{
public:
    struct Config {
        int channelCount = 8;
        // Explicit capture nodes. Empty means "auto-assign every usable node".
        std::vector<std::string> deviceOverride;
        int width = 1280;
        int height = 720;
        BufferMode bufferMode = BufferMode::Auto;
        int bufferCount = 4;
        // When false, `media-ctl` is never invoked; the pipeline must already
        // be configured by the application.
        bool configureSensorFormat = true;

        bool isValid() const noexcept
        {
            return channelCount > 0 && width > 0 && height > 0 && bufferCount >= 2;
        }
    };

    using FrameCallback = std::function<void(int channel, Frame frame)>;
    // `channel` is -1 for session-level errors (no devices, media-ctl failure).
    using StateCallback = std::function<void(int channel, ChannelState state, const Error &error)>;

    CameraSession();
    ~CameraSession();

    CameraSession(const CameraSession &) = delete;
    CameraSession &operator=(const CameraSession &) = delete;

    // Replaces the session configuration. Intended to be called while stopped;
    // while running it only updates the stored values for the next start().
    void setConfig(const Config &config);
    Config config() const;

    // Discovers devices (blocking; runs `media-ctl`) and re-computes the
    // channel assignment. Safe to call while stopped; avoid while streaming.
    void refreshDevices();
    // Returns the cached discovery result. The first call triggers discovery
    // (blocking; runs `media-ctl`).
    std::vector<DeviceInfo> devices() const;

    // Applies sensor formats (unless disabled), then starts every assigned
    // channel. Returns true if at least one channel is streaming.
    bool start();
    void stop();
    bool isRunning() const;

    // Restarts all streaming channels at the new resolution. Safe to call while
    // stopped (the new size is applied on the next start()).
    bool setResolution(int width, int height);

    int channelCount() const;
    int assignedChannelCount() const;
    std::string channelDevice(int channel) const;
    ChannelStats stats(int channel) const;
    int minFramesCaptured() const;

    void setFrameCallback(FrameCallback callback);
    void setStateCallback(StateCallback callback);

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

} // namespace camera
} // namespace cpmedia

#endif // CPMEDIA_CAMERA_SESSION_H
