#ifndef V4L_CAM_CAMERA_MANAGER_H
#define V4L_CAM_CAMERA_MANAGER_H

#include "v4l/camera/export.h"
#include "v4l/camera/frame.h"
#include "v4l/camera/types.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace v4l {
namespace camera {

// Owns one capture stream. The device is selected at construction and stays
// bound across start/stop. An invalid index is reported by start().
class V4L_CAM_API CameraManager
{
public:
    struct Config {
        CaptureConfig capture;
        // Skip changing the upstream format if it is configured externally.
        bool configureSensorFormat = true;
    };

    using FrameCallback = std::function<void(Frame frame)>;
    using ErrorCallback = std::function<void(const Error &error)>;

    // Uses a zero-based index into devices(). Discovery may run media-ctl.
    explicit CameraManager(int index);
    // Select from an existing snapshot without discovering again.
    CameraManager(int index, const std::vector<DeviceInfo> &devices);
    ~CameraManager();

    CameraManager(const CameraManager &) = delete;
    CameraManager &operator=(const CameraManager &) = delete;

    // With no arguments, returns usable devices in video-node number order.
    // Explicit paths are returned in the caller's order, with topology
    // metadata when known. Unknown paths are validated when opened.
    static std::vector<DeviceInfo> devices(const std::vector<std::string> &paths = {});

    int index() const noexcept;
    const DeviceInfo &device() const noexcept;

    // start/stop are serialized per instance. Do not call them or destroy
    // the instance from its callbacks. Release zero-copy frames before stop.
    bool start();
    bool start(const Config &config);
    void stop();
    bool isRunning() const noexcept;
    ChannelStats stats() const;

    // Frame callbacks run on the capture thread. Error callbacks may also
    // run on the thread calling start().
    void setFrameCallback(FrameCallback callback);
    void setErrorCallback(ErrorCallback callback);

private:
    class Impl;
    std::unique_ptr<Impl> m_impl;
};

} // namespace camera
} // namespace v4l

#endif // V4L_CAM_CAMERA_MANAGER_H
