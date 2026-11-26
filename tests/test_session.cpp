#include "cpmedia/camera/camera_session.h"

#include <cstdio>

int main()
{
    cpmedia::camera::CameraSession session;
    auto config = session.config();
    config.channelCount = 2;
    config.deviceOverride = {"/dev/null"};
    config.configureSensorFormat = false;
    session.setConfig(config);

    // One populated source slot (which fails V4L2 setup), one empty slot.
    if (session.start() || session.assignedChannelCount() != 1) {
        std::fprintf(stderr, "FAIL: expected one assigned channel and no running stream\n");
        return 1;
    }
    session.stop();
    return 0;
}
