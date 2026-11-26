#ifndef CPMEDIA_CAMERA_INTERNAL_MEDIA_TOPOLOGY_PARSER_H
#define CPMEDIA_CAMERA_INTERNAL_MEDIA_TOPOLOGY_PARSER_H

#include "cpmedia/camera/types.h"

#include <string>
#include <vector>

namespace cpmedia {
namespace camera {
namespace detail {

// Parses the text output of `media-ctl -d <node> -p` and fills in the
// mediaNode / sensorEntity / sensorPad / mbusFormat / captureEnabled fields of
// the matching entries in `devices` (matched by videoNode).
//
// Exposed as a pure function so it can be unit-tested without hardware.
bool parseMediaTopologyText(const std::string &text, const std::string &mediaNode,
                            std::vector<DeviceInfo> *devices);

} // namespace detail
} // namespace camera
} // namespace cpmedia

#endif // CPMEDIA_CAMERA_INTERNAL_MEDIA_TOPOLOGY_PARSER_H
