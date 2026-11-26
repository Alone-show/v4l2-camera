#ifndef V4L_CAM_VERSION_H
#define V4L_CAM_VERSION_H

#include "v4l/camera/export.h"

#define V4L_CAM_VERSION_MAJOR 1
#define V4L_CAM_VERSION_MINOR 0
#define V4L_CAM_VERSION_PATCH 0
#define V4L_CAM_VERSION_STRING "1.0.0"

namespace v4l {
namespace camera {

// Returns the SDK version as a "major.minor.patch" string.
V4L_CAM_API const char *versionString() noexcept;

} // namespace camera
} // namespace v4l

#endif // V4L_CAM_VERSION_H
