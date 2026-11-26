#ifndef CPMEDIA_CAMERA_DEVICE_ENUMERATOR_H
#define CPMEDIA_CAMERA_DEVICE_ENUMERATOR_H

#include "cpmedia/camera/export.h"
#include "cpmedia/camera/types.h"

#include <vector>

namespace cpmedia {
namespace camera {

// Discovers V4L2 capture nodes and resolves each node's upstream sensor with
// the media controller topology.
//
// Discovery shells out to `media-ctl -d <node> -p`, so `media-ctl` must be on
// PATH. Nodes whose topology cannot be read are still reported with
// captureEnabled == false.
class CPMEDIA_CAMERA_API DeviceEnumerator
{
public:
    static std::vector<DeviceInfo> enumerate();
};

} // namespace camera
} // namespace cpmedia

#endif // CPMEDIA_CAMERA_DEVICE_ENUMERATOR_H
