#ifndef CPMEDIA_CAMERA_SENSOR_CONFIGURATOR_H
#define CPMEDIA_CAMERA_SENSOR_CONFIGURATOR_H

#include "cpmedia/camera/export.h"
#include "cpmedia/camera/types.h"

#include <string>
#include <vector>

namespace cpmedia {
namespace camera {

// Sets the media bus format of upstream sensors through `media-ctl`.
//
// Formatting typically requires root privileges (or a writable media node).
// Applications that pre-configure their pipeline can disable this step through
// CameraSession::Config::configureSensorFormat.
class CPMEDIA_CAMERA_API SensorConfigurator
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
} // namespace cpmedia

#endif // CPMEDIA_CAMERA_SENSOR_CONFIGURATOR_H
