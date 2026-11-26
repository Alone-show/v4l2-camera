#include "v4l/camera/version.h"

namespace v4l {
namespace camera {

const char *versionString() noexcept
{
    return V4L_CAM_VERSION_STRING;
}

} // namespace camera
} // namespace v4l
