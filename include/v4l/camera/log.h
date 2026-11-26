#ifndef V4L_CAM_LOG_H
#define V4L_CAM_LOG_H

#include "v4l/camera/export.h"

#include <functional>
#include <string>

namespace v4l {
namespace camera {

enum class LogLevel {
    Debug,
    Info,
    Warning,
    Error,
};

using LogSink = std::function<void(LogLevel level, const std::string &message)>;

// Installs a process-wide log sink. Passing an empty function restores the
// default (warnings/errors to stderr). The sink may be called from capture
// threads and must be thread-safe.
V4L_CAM_API void setLogSink(LogSink sink);

V4L_CAM_API void logMessage(LogLevel level, const std::string &message);

} // namespace camera
} // namespace v4l

#endif // V4L_CAM_LOG_H
