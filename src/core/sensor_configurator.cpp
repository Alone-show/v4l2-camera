#include "cpmedia/camera/sensor_configurator.h"

#include "cpmedia/camera/log.h"
#include "media_ctl_platform.h"
#include "process.h"

#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace cpmedia {
namespace camera {

namespace {

constexpr int kMediaCtlTimeoutMs = 10000;

std::string trim(const std::string &value)
{
    const std::string whitespace = " \t\r\n";
    const std::size_t first = value.find_first_not_of(whitespace);
    if (first == std::string::npos) {
        return std::string();
    }
    const std::size_t last = value.find_last_not_of(whitespace);
    return value.substr(first, last - first + 1);
}

} // namespace

std::vector<std::string> SensorConfigurator::buildCommand(const DeviceInfo &info, int width,
                                                          int height)
{
    if (!info.hasSensor() || info.mediaNode.empty() || width <= 0 || height <= 0) {
        return {};
    }

    const std::string mbus = info.mbusFormat.empty() ? detail::kDefaultMbusFormat : info.mbusFormat;
    std::ostringstream value;
    value << '"' << info.sensorEntity << "\":" << info.sensorPad << " [fmt:" << mbus << '/'
           << width << 'x' << height << detail::kMediaCtlFieldOption << ']';

    auto command = detail::mediaCtlCommand(info.mediaNode);
    command.emplace_back("-V");
    command.push_back(value.str());
    return command;
}

bool SensorConfigurator::execute(const std::vector<std::string> &command, Error *error)
{
    if (command.empty()) {
        return true;
    }

    const detail::ProcessResult result = detail::runProcess(command, kMediaCtlTimeoutMs);
    if (!result.started || (!result.timedOut && result.exitCode == 127)) {
        if (error != nullptr) {
            *error = {ErrorCode::MediaCtlFailed, "Could not execute " + command.front()};
        }
        return false;
    }
    if (result.timedOut) {
        if (error != nullptr) {
            *error = {ErrorCode::MediaCtlFailed, "media-ctl timed out"};
        }
        return false;
    }
    if (result.exitCode != 0) {
        std::string message = trim(result.err);
        if (message.empty()) {
            message = "media-ctl failed (rc=" + std::to_string(result.exitCode) + ")";
        }
        if (error != nullptr) {
            *error = {ErrorCode::MediaCtlFailed, message};
        }
        return false;
    }

    std::string printable;
    for (const std::string &part : command) {
        if (!printable.empty()) {
            printable += ' ';
        }
        printable += part;
    }
    logMessage(LogLevel::Debug, "[media-ctl] " + printable);
    return true;
}

bool SensorConfigurator::apply(const std::vector<DeviceInfo> &devices, int width, int height,
                               Error *error)
{
    std::set<std::string> seen;
    for (const DeviceInfo &info : devices) {
        if (!info.hasSensor() || info.mediaNode.empty()) {
            continue;
        }

        const std::string key = info.mediaNode + "|" + info.sensorEntity + "|"
            + std::to_string(info.sensorPad);
        if (!seen.insert(key).second) {
            continue;
        }

        const std::vector<std::string> command = buildCommand(info, width, height);
        if (command.empty()) {
            continue;
        }
        if (!execute(command, error)) {
            return false;
        }
    }
    return true;
}

} // namespace camera
} // namespace cpmedia
