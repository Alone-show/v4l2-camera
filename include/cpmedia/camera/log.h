#ifndef CPMEDIA_CAMERA_LOG_H
#define CPMEDIA_CAMERA_LOG_H

#include "cpmedia/camera/export.h"

#include <functional>
#include <string>

namespace cpmedia {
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
CPMEDIA_CAMERA_API void setLogSink(LogSink sink);

CPMEDIA_CAMERA_API void logMessage(LogLevel level, const std::string &message);

} // namespace camera
} // namespace cpmedia

#endif // CPMEDIA_CAMERA_LOG_H
