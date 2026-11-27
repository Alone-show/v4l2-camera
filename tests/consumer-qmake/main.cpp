#include <v4l/camera/camera_manager.h>
#include <v4l/camera/version.h>

#include <cstdio>
#include <cstring>

int main()
{
    if (std::strcmp(v4l::camera::versionString(), V4L_CAM_VERSION_STRING) != 0) {
        std::fprintf(stderr, "SDK version mismatch\n");
        return 1;
    }

    v4l::camera::CameraManager camera(7, {});
    if (camera.index() != 7 || camera.isRunning()) {
        std::fprintf(stderr, "unexpected camera state\n");
        return 1;
    }

    std::printf("v4l-cam qmake consumer OK (SDK %s)\n",
                v4l::camera::versionString());
    return 0;
}
