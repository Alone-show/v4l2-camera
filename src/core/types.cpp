#include "cpmedia/camera/types.h"

namespace cpmedia {
namespace camera {

const char *toString(ChannelState state) noexcept
{
    switch (state) {
    case ChannelState::Idle:
        return "Idle";
    case ChannelState::Starting:
        return "Starting";
    case ChannelState::Streaming:
        return "Streaming";
    case ChannelState::Stopped:
        return "Stopped";
    case ChannelState::Error:
        return "Error";
    }
    return "Unknown";
}

const char *toString(ErrorCode code) noexcept
{
    switch (code) {
    case ErrorCode::None:
        return "None";
    case ErrorCode::InvalidArgument:
        return "InvalidArgument";
    case ErrorCode::DeviceNotFound:
        return "DeviceNotFound";
    case ErrorCode::DeviceOpenFailed:
        return "DeviceOpenFailed";
    case ErrorCode::DeviceCapability:
        return "DeviceCapability";
    case ErrorCode::FormatUnsupported:
        return "FormatUnsupported";
    case ErrorCode::BufferSetupFailed:
        return "BufferSetupFailed";
    case ErrorCode::StreamFailed:
        return "StreamFailed";
    case ErrorCode::MediaCtlFailed:
        return "MediaCtlFailed";
    case ErrorCode::NotRunning:
        return "NotRunning";
    case ErrorCode::Internal:
        return "Internal";
    }
    return "Unknown";
}

} // namespace camera
} // namespace cpmedia
