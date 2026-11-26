#ifndef CPMEDIA_CAMERA_VIDEO_SOURCE_H
#define CPMEDIA_CAMERA_VIDEO_SOURCE_H

#include "cpmedia/camera/export.h"
#include "cpmedia/camera/frame.h"
#include "cpmedia/camera/types.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace cpmedia {
namespace camera {

namespace detail {
class VideoSourceImpl;
} // namespace detail

// Captures NV12 frames from a single V4L2 node on an internal thread.
//
// Contract:
//  - start()/stop() are serialized internally but must not be called from a
//    frame or error callback.
//  - The frame callback runs on the capture thread. The Frame handle stays
//    valid after the callback returns and may be forwarded to another thread.
//  - Error callbacks run on the capture thread or on the thread calling
//    start().
class CPMEDIA_CAMERA_API VideoSource
{
public:
    using FrameCallback = std::function<void(Frame frame)>;
    using ErrorCallback = std::function<void(const Error &error)>;

    VideoSource();
    ~VideoSource();

    VideoSource(const VideoSource &) = delete;
    VideoSource &operator=(const VideoSource &) = delete;

    bool start(const std::string &devicePath, const CaptureConfig &config);
    void stop();

    bool isRunning() const noexcept;
    int width() const noexcept;
    int height() const noexcept;
    bool isZeroCopy() const noexcept;
    std::uint64_t streamGeneration() const noexcept;
    ChannelStats stats() const;

    void setFrameCallback(FrameCallback callback);
    void setErrorCallback(ErrorCallback callback);

private:
    std::shared_ptr<detail::VideoSourceImpl> m_impl;
};

} // namespace camera
} // namespace cpmedia

#endif // CPMEDIA_CAMERA_VIDEO_SOURCE_H
