#include "cpmedia/camera/log.h"

#include <cstdio>
#include <mutex>

namespace cpmedia {
namespace camera {

namespace {

std::mutex &sinkMutex()
{
    static std::mutex mutex;
    return mutex;
}

LogSink &sink()
{
    static LogSink sink;
    return sink;
}

const char *levelName(LogLevel level)
{
    switch (level) {
    case LogLevel::Debug:
        return "debug";
    case LogLevel::Info:
        return "info";
    case LogLevel::Warning:
        return "warning";
    case LogLevel::Error:
        return "error";
    }
    return "log";
}

} // namespace

void setLogSink(LogSink newSink)
{
    std::lock_guard<std::mutex> lock(sinkMutex());
    sink() = std::move(newSink);
}

void logMessage(LogLevel level, const std::string &message)
{
    LogSink copy;
    {
        std::lock_guard<std::mutex> lock(sinkMutex());
        copy = sink();
    }

    if (copy) {
        copy(level, message);
        return;
    }

    if (level == LogLevel::Warning || level == LogLevel::Error) {
        std::fprintf(stderr, "[cpmedia-camera %s] %s\n", levelName(level), message.c_str());
    }
}

} // namespace camera
} // namespace cpmedia
