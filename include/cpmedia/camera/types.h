#ifndef CPMEDIA_CAMERA_TYPES_H
#define CPMEDIA_CAMERA_TYPES_H

#include "cpmedia/camera/export.h"

#include <cstdint>
#include <string>
#include <vector>

namespace cpmedia {
namespace camera {

enum class PixelFormat {
    Nv12,
    Unknown,
};

enum class BufferMode {
    // Try the zero-copy dma-buf path first and fall back to CPU copies.
    Auto,
    // Require dma-buf export (VIDIOC_EXPBUF); fail if the driver rejects it.
    ZeroCopy,
    // Use mmap + a CPU copy into an SDK-owned buffer.
    Copy,
};

enum class ChannelState {
    Idle,
    Starting,
    Streaming,
    Stopped,
    Error,
};

enum class ErrorCode {
    None = 0,
    InvalidArgument,
    DeviceNotFound,
    DeviceOpenFailed,
    DeviceCapability,
    FormatUnsupported,
    BufferSetupFailed,
    StreamFailed,
    MediaCtlFailed,
    NotRunning,
    Internal,
};

struct Error {
    ErrorCode code = ErrorCode::None;
    std::string message;

    bool isError() const noexcept { return code != ErrorCode::None; }
    explicit operator bool() const noexcept { return isError(); }
    void clear() noexcept
    {
        code = ErrorCode::None;
        message.clear();
    }
};

// One V4L2 capture node and (when the media controller has topology for it)
// the upstream sensor entity/pad that feeds it.
struct DeviceInfo {
    std::string videoNode;
    std::string mediaNode;
    std::string sensorEntity;
    int sensorPad = -1;
    std::string mbusFormat;

    std::string driver;
    std::string card;
    bool multiPlanar = false;
    bool captureEnabled = false;

    bool hasSensor() const noexcept
    {
        return !sensorEntity.empty() && sensorPad >= 0;
    }
    bool isUsable() const noexcept { return hasSensor() && captureEnabled; }
};

struct CaptureConfig {
    int width = 1280;
    int height = 720;
    PixelFormat format = PixelFormat::Nv12;
    BufferMode bufferMode = BufferMode::Auto;
    int bufferCount = 4;

    bool isValid() const noexcept
    {
        return width > 0 && height > 0 && bufferCount >= 2 && format == PixelFormat::Nv12;
    }
};

struct ChannelStats {
    int channel = -1;
    ChannelState state = ChannelState::Idle;
    int frames = 0;
    int dropped = 0;
    int width = 0;
    int height = 0;
    bool zeroCopy = false;
    Error lastError;
};

CPMEDIA_CAMERA_API const char *toString(ChannelState state) noexcept;
CPMEDIA_CAMERA_API const char *toString(ErrorCode code) noexcept;

} // namespace camera
} // namespace cpmedia

#endif // CPMEDIA_CAMERA_TYPES_H
