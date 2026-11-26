#include <v4l/camera/camera_session.h>
#include <v4l/camera/version.h>

#include <cstdio>
#include <cstring>

int main()
{
    if (std::strcmp(v4l::camera::versionString(), V4L_CAM_VERSION_STRING) != 0) {
        std::fprintf(stderr, "SDK version mismatch\n");
        return 1;
    }

    v4l::camera::CameraSession session;
    v4l::camera::CameraSession::Config config;
    config.channelCount = 3;
    config.width = 1280;
    config.height = 720;
    session.setConfig(config);

    if (session.channelCount() != 3) {
        std::fprintf(stderr, "channel count mismatch\n");
        return 1;
    }

    std::printf("v4l-cam consumer OK (SDK %s)\n", v4l::camera::versionString());
    return 0;
}
