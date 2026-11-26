#include "v4l/camera/sensor_configurator.h"

#include <cstdio>
#include <string>
#include <vector>

namespace {

int g_failures = 0;

void check(bool condition, const char *message)
{
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        ++g_failures;
    }
}

std::vector<std::string> expectedCommand(const std::string &node, const std::string &value)
{
#ifdef V4L_CAM_TEST_ANDROID_MEDIA_CTL
    return {"/system/xbin/su", "0", "/vendor/bin/media-ctl", "-d", node, "-V", value + "]"};
#else
    return {"media-ctl", "-d", node, "-V", value + " field:none]"};
#endif
}

void testDefaultCommand()
{
    v4l::camera::DeviceInfo info;
    info.mediaNode = "/dev/media0";
    info.sensorEntity = "m00_b_nvp6158 3-0030";
    info.sensorPad = 0;

    const std::vector<std::string> command =
        v4l::camera::SensorConfigurator::buildCommand(info, 1920, 1080);
#ifdef V4L_CAM_TEST_ANDROID_MEDIA_CTL
    const char *format = "UYVY2X8";
#else
    const char *format = "UYVY8_2X8";
#endif
    check(command == expectedCommand("/dev/media0",
                                     std::string("\"m00_b_nvp6158 3-0030\":0 [fmt:") + format
                                         + "/1920x1080"),
          "default mbus format command");
}

void testCustomFormat()
{
    v4l::camera::DeviceInfo info;
    info.mediaNode = "/dev/media1";
    info.sensorEntity = "m00_b_rn6864m 3-002c";
    info.sensorPad = 1;
    info.mbusFormat = "NV12_1X12";

    const std::vector<std::string> command =
        v4l::camera::SensorConfigurator::buildCommand(info, 1280, 720);
    check(command == expectedCommand("/dev/media1",
                                     "\"m00_b_rn6864m 3-002c\":1 [fmt:NV12_1X12/1280x720"),
          "custom mbus format command");
}

void testNoSensor()
{
    v4l::camera::DeviceInfo info;
    info.videoNode = "/dev/video0";

    check(v4l::camera::SensorConfigurator::buildCommand(info, 1280, 720).empty(),
          "no command without a sensor");
}

#ifdef V4L_CAM_TEST_ANDROID_MEDIA_CTL
void testDiscoveredRockchipFormat()
{
    v4l::camera::DeviceInfo info;
    info.mediaNode = "/dev/media1";
    info.sensorEntity = "m00_b_rn6864m 3-002c";
    info.sensorPad = 0;
    info.mbusFormat = "UYVY2X8";

    check(v4l::camera::SensorConfigurator::buildCommand(info, 1280, 720)
              == expectedCommand("/dev/media1",
                                 "\"m00_b_rn6864m 3-002c\":0 [fmt:UYVY2X8/1280x720"),
          "Android vendor command for discovered Rockchip format");
}
#endif

void testInvalidSize()
{
    v4l::camera::DeviceInfo info;
    info.mediaNode = "/dev/media0";
    info.sensorEntity = "sensor";
    info.sensorPad = 0;

    check(v4l::camera::SensorConfigurator::buildCommand(info, 0, 720).empty(),
          "no command for an invalid size");
}

void testApplyWithoutSensors()
{
    std::vector<v4l::camera::DeviceInfo> devices(2);
    devices[0].videoNode = "/dev/video0";
    devices[1].videoNode = "/dev/video1";

    v4l::camera::Error error;
    check(v4l::camera::SensorConfigurator::apply(devices, 1280, 720, &error),
          "apply succeeds when there is nothing to configure");
    check(!error.isError(), "no error recorded");
}

} // namespace

int main()
{
    testDefaultCommand();
    testCustomFormat();
    testNoSensor();
    testInvalidSize();
    testApplyWithoutSensors();
#ifdef V4L_CAM_TEST_ANDROID_MEDIA_CTL
    testDiscoveredRockchipFormat();
#endif

    if (g_failures != 0) {
        std::fprintf(stderr, "%d sensor config test(s) failed\n", g_failures);
        return 1;
    }
    std::printf("sensor config tests passed\n");
    return 0;
}
