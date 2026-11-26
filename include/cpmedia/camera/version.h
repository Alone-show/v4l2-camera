#ifndef CPMEDIA_CAMERA_VERSION_H
#define CPMEDIA_CAMERA_VERSION_H

#include "cpmedia/camera/export.h"

#define CPMEDIA_CAMERA_VERSION_MAJOR 1
#define CPMEDIA_CAMERA_VERSION_MINOR 0
#define CPMEDIA_CAMERA_VERSION_PATCH 0
#define CPMEDIA_CAMERA_VERSION_STRING "1.0.0"

namespace cpmedia {
namespace camera {

// Returns the SDK version as a "major.minor.patch" string.
CPMEDIA_CAMERA_API const char *versionString() noexcept;

} // namespace camera
} // namespace cpmedia

#endif // CPMEDIA_CAMERA_VERSION_H
