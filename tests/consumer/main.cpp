#include <cpmedia/camera/camera_session.h>
#include <cpmedia/camera/version.h>

#include <cstdio>
#include <cstring>

int main()
{
    if (std::strcmp(cpmedia::camera::versionString(), CPMEDIA_CAMERA_VERSION_STRING) != 0) {
        std::fprintf(stderr, "SDK version mismatch\n");
        return 1;
    }

    cpmedia::camera::CameraSession session;
    cpmedia::camera::CameraSession::Config config;
    config.channelCount = 3;
    config.width = 1280;
    config.height = 720;
    session.setConfig(config);

    if (session.channelCount() != 3) {
        std::fprintf(stderr, "channel count mismatch\n");
        return 1;
    }

    std::printf("cpmedia-camera consumer OK (SDK %s)\n", cpmedia::camera::versionString());
    return 0;
}
