#ifndef V4L_CAM_DEVICE_ENUMERATOR_H
#define V4L_CAM_DEVICE_ENUMERATOR_H

#include "v4l/camera/export.h"
#include "v4l/camera/types.h"

#include <vector>

namespace v4l {
namespace camera {

// Discovers V4L2 capture nodes and resolves each node's upstream sensor with
// the media controller topology.
//
// Discovery shells out to `media-ctl -d <node> -p`, so `media-ctl` must be on
// PATH. Nodes whose topology cannot be read are still reported with
// captureEnabled == false.
class V4L_CAM_API DeviceEnumerator
{
public:
    static std::vector<DeviceInfo> enumerate();
};

} // namespace camera
} // namespace v4l

#endif // V4L_CAM_DEVICE_ENUMERATOR_H
