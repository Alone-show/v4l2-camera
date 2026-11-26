#include "cpmedia/camera/device_enumerator.h"

#include "cpmedia/camera/log.h"
#include "media_ctl_platform.h"
#include "media_topology_parser.h"
#include "process.h"

#include <algorithm>
#include <cstring>
#include <memory>
#include <regex>
#include <string>
#include <vector>

#include <dirent.h>
#include <fcntl.h>
#include <linux/videodev2.h>
#include <sys/ioctl.h>
#include <unistd.h>

namespace cpmedia {
namespace camera {

namespace {

constexpr int kMediaCtlTimeoutMs = 5000;

struct NodeEntry {
    int index = -1;
    std::string path;
};

bool queryVideoNode(const std::string &path, DeviceInfo *info)
{
    const int fd = ::open(path.c_str(), O_RDWR | O_NONBLOCK, 0);
    if (fd < 0) {
        return false;
    }

    v4l2_capability cap;
    std::memset(&cap, 0, sizeof(cap));
    const bool queried = ::ioctl(fd, VIDIOC_QUERYCAP, &cap) == 0;
    ::close(fd);
    if (!queried) {
        return false;
    }

    info->driver = reinterpret_cast<const char *>(cap.driver);
    info->card = reinterpret_cast<const char *>(cap.card);
    info->multiPlanar = (cap.capabilities & V4L2_CAP_VIDEO_CAPTURE_MPLANE) != 0;
    const bool singlePlanar = (cap.capabilities & V4L2_CAP_VIDEO_CAPTURE) != 0;
    const bool streaming = (cap.capabilities & V4L2_CAP_STREAMING) != 0;
    return (info->multiPlanar || singlePlanar) && streaming;
}

std::vector<NodeEntry> listNodes(const std::string &pattern)
{
    const std::regex nameRegex(pattern);
    std::vector<NodeEntry> nodes;
    const auto closeDirectory = [](DIR *directory) { ::closedir(directory); };
    const std::unique_ptr<DIR, decltype(closeDirectory)> directory(::opendir("/dev"),
                                                                  closeDirectory);
    if (!directory) {
        return nodes;
    }

    while (const dirent *entry = ::readdir(directory.get())) {
        const std::string name = entry->d_name;
        std::smatch match;
        if (!std::regex_match(name, match, nameRegex)) {
            continue;
        }
        NodeEntry node;
        node.index = std::stoi(match[1].str());
        node.path = "/dev/" + name;
        nodes.push_back(node);
    }

    std::sort(nodes.begin(), nodes.end(),
              [](const NodeEntry &a, const NodeEntry &b) { return a.index < b.index; });
    return nodes;
}

} // namespace

std::vector<DeviceInfo> DeviceEnumerator::enumerate()
{
    std::vector<DeviceInfo> devices;

    const std::vector<NodeEntry> videoNodes = listNodes(R"(^video([0-9]+)$)");
    devices.reserve(videoNodes.size());
    for (const NodeEntry &node : videoNodes) {
        DeviceInfo info;
        info.videoNode = node.path;
        if (queryVideoNode(node.path, &info)) {
            devices.push_back(info);
        }
    }

    const std::vector<NodeEntry> mediaNodes = listNodes(R"(^media([0-9]+)$)");
    for (const NodeEntry &node : mediaNodes) {
        auto command = detail::mediaCtlCommand(node.path);
        command.emplace_back("-p");
        const detail::ProcessResult result =
            detail::runProcess(command, kMediaCtlTimeoutMs);
        if (!result.started || result.timedOut || result.exitCode != 0) {
            std::string message = result.err;
            if (result.exitCode == 127) {
                message = std::string("could not execute ") + command.front();
            } else if (message.empty()) {
                message = "no output";
            }
            logMessage(LogLevel::Warning,
                       "media-ctl failed for " + node.path + ": " + message);
            continue;
        }

        logMessage(LogLevel::Debug,
                   "[discover] " + node.path + " media-ctl -p output:\n" + result.out);
        detail::parseMediaTopologyText(result.out, node.path, &devices);
    }

    return devices;
}

} // namespace camera
} // namespace cpmedia
