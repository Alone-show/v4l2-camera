#ifndef V4L_CAM_SENSOR_CONFIGURATOR_H
#define V4L_CAM_SENSOR_CONFIGURATOR_H

#include "v4l/camera/export.h"
#include "v4l/camera/types.h"

#include <string>
#include <vector>

namespace v4l {
namespace camera {

// Sets the media bus format of upstream sensors through `media-ctl`.
//
// On Android the command is executed through the firmware-provided
// `/system/xbin/su`, because `media-ctl` needs root to configure the media
// graph. On other platforms it is executed directly.
//
// Formatting typically requires root privileges (or a writable media node).
// Applications that pre-configure their pipeline can disable this step through
// CameraManager::Config::configureSensorFormat.
class V4L_CAM_API SensorConfigurator
{
public:
    // Builds: media-ctl -d <mediaNode> -V '"<entity>":<pad> [fmt:<mbus>/<w>x<h> field:none]'
    static std::vector<std::string> buildCommand(const DeviceInfo &info, int width, int height);

    static bool execute(const std::vector<std::string> &command, Error *error = nullptr);

    // Applies the format to every distinct (media node, sensor entity, pad)
    // tuple. Shared multi-channel sensors are configured exactly once.
    static bool apply(const std::vector<DeviceInfo> &devices, int width, int height,
                      Error *error = nullptr);
};

} // namespace camera
} // namespace v4l

#endif // V4L_CAM_SENSOR_CONFIGURATOR_H
