#include "media_topology_parser.h"

#include <algorithm>
#include <map>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace cpmedia {
namespace camera {
namespace detail {

namespace {

struct PadInfo {
    bool isSource = false;
    std::string format;
};

struct LinkInfo {
    std::string sourceEntity;
    int sourcePad = -1;
    std::string sinkEntity;
    int sinkPad = -1;
    bool enabled = false;
};

struct EntityInfo {
    std::string name;
    bool isNode = false;
    bool isSensor = false;
    std::string videoNode;
    std::map<int, PadInfo> pads;
};

const std::regex &entityRegex()
{
    static const std::regex re(
        R"(^- entity [0-9]+: (.*?) \([0-9]+ pads?, [0-9]+ links?\)\s*$)");
    return re;
}

const std::regex &nodeRegex()
{
    static const std::regex re(R"(device node name (/dev/video[0-9]+))");
    return re;
}

const std::regex &sensorRegex()
{
    static const std::regex re(R"(type V4L2 subdev subtype (Camera Sensor|Sensor))");
    return re;
}

const std::regex &padRegex()
{
    static const std::regex re(R"(^\s*pad([0-9]+): (Sink|Source))");
    return re;
}

const std::regex &formatRegex()
{
    static const std::regex re(R"(\[fmt:([A-Za-z0-9_]+)/)");
    return re;
}

const std::regex &outLinkRegex()
{
    static const std::regex re(R"rx(^\s*->\s*"([^"]+)":([0-9]+)\s*\[(.*)\])rx");
    return re;
}

const std::regex &inLinkRegex()
{
    static const std::regex re(R"rx(^\s*<-\s*"([^"]+)":([0-9]+)\s*\[(.*)\])rx");
    return re;
}

const LinkInfo *enabledUpstreamLink(const std::vector<LinkInfo> &links, const std::string &entity)
{
    for (const LinkInfo &link : links) {
        if (link.enabled && link.sinkEntity == entity) {
            return &link;
        }
    }
    return nullptr;
}

// Walks upstream from a capture node through intermediate sub-devices (CSI-2
// bridge, D-PHY, ...) until a sensor sub-device is reached.
bool resolveSensor(const std::map<std::string, EntityInfo> &entities,
                   const std::vector<LinkInfo> &links, const std::string &startEntity,
                   int startPad, DeviceInfo *info)
{
    std::string entity = startEntity;
    int pad = startPad;
    std::set<std::string> visited;

    while (!entity.empty() && visited.insert(entity).second) {
        const auto it = entities.find(entity);
        if (it == entities.end()) {
            return false;
        }
        const EntityInfo &current = it->second;
        if (current.isSensor) {
            info->sensorEntity = entity;
            info->sensorPad = pad;
            const auto padIt = current.pads.find(pad);
            if (padIt != current.pads.end()) {
                info->mbusFormat = padIt->second.format;
            }
            return true;
        }

        const LinkInfo *upstream = enabledUpstreamLink(links, entity);
        if (upstream == nullptr) {
            return false;
        }
        entity = upstream->sourceEntity;
        pad = upstream->sourcePad;
    }
    return false;
}

} // namespace

bool parseMediaTopologyText(const std::string &text, const std::string &mediaNode,
                            std::vector<DeviceInfo> *devices)
{
    if (devices == nullptr) {
        return false;
    }

    std::map<std::string, EntityInfo> entities;
    std::vector<LinkInfo> links;
    EntityInfo *currentEntity = nullptr;
    int currentPad = -1;

    std::istringstream stream(text);
    std::string line;
    while (std::getline(stream, line)) {
        std::smatch match;
        if (std::regex_search(line, match, entityRegex())) {
            EntityInfo entity;
            entity.name = match[1].str();
            currentEntity = &entities[entity.name];
            currentEntity->name = entity.name;
            currentPad = -1;
            continue;
        }
        if (currentEntity == nullptr) {
            continue;
        }

        if (line.find("type Node") != std::string::npos) {
            currentEntity->isNode = true;
        }
        if (std::regex_search(line, match, sensorRegex())) {
            currentEntity->isSensor = true;
        }
        // Vendor decoders do not always report themselves as Camera Sensor.
        if (currentEntity->name.find("rn6864m") != std::string::npos
            || currentEntity->name.find("nvp6158") != std::string::npos) {
            currentEntity->isSensor = true;
        }

        if (std::regex_search(line, match, nodeRegex())) {
            currentEntity->videoNode = match[1].str();
        }

        if (std::regex_search(line, match, padRegex())) {
            currentPad = std::stoi(match[1].str());
            PadInfo pad;
            pad.isSource = match[2].str() == "Source";
            currentEntity->pads[currentPad] = pad;
            continue;
        }

        if (std::regex_search(line, match, formatRegex()) && currentPad >= 0) {
            currentEntity->pads[currentPad].format = match[1].str();
        }

        if (std::regex_search(line, match, outLinkRegex())) {
            LinkInfo link;
            link.sourceEntity = currentEntity->name;
            link.sourcePad = currentPad;
            link.sinkEntity = match[1].str();
            link.sinkPad = std::stoi(match[2].str());
            link.enabled = match[3].str().find("ENABLED") != std::string::npos;
            links.push_back(link);
            continue;
        }

        if (std::regex_search(line, match, inLinkRegex())) {
            LinkInfo link;
            link.sourceEntity = match[1].str();
            link.sourcePad = std::stoi(match[2].str());
            link.sinkEntity = currentEntity->name;
            link.sinkPad = currentPad;
            link.enabled = match[3].str().find("ENABLED") != std::string::npos;
            links.push_back(link);
        }
    }

    if (entities.empty()) {
        return false;
    }

    for (const auto &entry : entities) {
        const EntityInfo &entity = entry.second;
        if (!entity.isNode || entity.videoNode.empty()) {
            continue;
        }

        auto deviceIt = std::find_if(devices->begin(), devices->end(),
                                     [&entity](const DeviceInfo &info) {
                                         return info.videoNode == entity.videoNode;
                                     });
        if (deviceIt == devices->end()) {
            continue;
        }

        const LinkInfo *upstream = enabledUpstreamLink(links, entity.name);
        if (upstream == nullptr) {
            continue;
        }

        deviceIt->captureEnabled = true;
        deviceIt->mediaNode = mediaNode;
        resolveSensor(entities, links, upstream->sourceEntity, upstream->sourcePad, &(*deviceIt));
    }

    return true;
}

} // namespace detail
} // namespace camera
} // namespace cpmedia
