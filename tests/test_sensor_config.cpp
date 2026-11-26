#include "cpmedia/camera/sensor_configurator.h"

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
#ifdef CPMEDIA_TEST_ANDROID_MEDIA_CTL
#ifdef CPMEDIA_ANDROID_MEDIA_CTL_SU
    return {"/system/xbin/su", "0", "/vendor/bin/media-ctl", "-d", node, "-V", value + "]"};
#else
    return {"/vendor/bin/media-ctl", "-d", node, "-V", value + "]"};
#endif
#else
    return {"media-ctl", "-d", node, "-V", value + " field:none]"};
#endif
}

void testDefaultCommand()
{
    cpmedia::camera::DeviceInfo info;
    info.mediaNode = "/dev/media0";
    info.sensorEntity = "m00_b_nvp6158 3-0030";
    info.sensorPad = 0;

    const std::vector<std::string> command =
        cpmedia::camera::SensorConfigurator::buildCommand(info, 1920, 1080);
#ifdef CPMEDIA_TEST_ANDROID_MEDIA_CTL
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
    cpmedia::camera::DeviceInfo info;
    info.mediaNode = "/dev/media1";
    info.sensorEntity = "m00_b_rn6864m 3-002c";
    info.sensorPad = 1;
    info.mbusFormat = "NV12_1X12";

    const std::vector<std::string> command =
        cpmedia::camera::SensorConfigurator::buildCommand(info, 1280, 720);
    check(command == expectedCommand("/dev/media1",
                                     "\"m00_b_rn6864m 3-002c\":1 [fmt:NV12_1X12/1280x720"),
          "custom mbus format command");
}

void testNoSensor()
{
    cpmedia::camera::DeviceInfo info;
    info.videoNode = "/dev/video0";

    check(cpmedia::camera::SensorConfigurator::buildCommand(info, 1280, 720).empty(),
          "no command without a sensor");
}

#ifdef CPMEDIA_TEST_ANDROID_MEDIA_CTL
void testDiscoveredRockchipFormat()
{
    cpmedia::camera::DeviceInfo info;
    info.mediaNode = "/dev/media1";
    info.sensorEntity = "m00_b_rn6864m 3-002c";
    info.sensorPad = 0;
    info.mbusFormat = "UYVY2X8";

    check(cpmedia::camera::SensorConfigurator::buildCommand(info, 1280, 720)
              == expectedCommand("/dev/media1",
                                 "\"m00_b_rn6864m 3-002c\":0 [fmt:UYVY2X8/1280x720"),
          "Android vendor command for discovered Rockchip format");
}
#endif

void testInvalidSize()
{
    cpmedia::camera::DeviceInfo info;
    info.mediaNode = "/dev/media0";
    info.sensorEntity = "sensor";
    info.sensorPad = 0;

    check(cpmedia::camera::SensorConfigurator::buildCommand(info, 0, 720).empty(),
          "no command for an invalid size");
}

void testApplyWithoutSensors()
{
    std::vector<cpmedia::camera::DeviceInfo> devices(2);
    devices[0].videoNode = "/dev/video0";
    devices[1].videoNode = "/dev/video1";

    cpmedia::camera::Error error;
    check(cpmedia::camera::SensorConfigurator::apply(devices, 1280, 720, &error),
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
#ifdef CPMEDIA_TEST_ANDROID_MEDIA_CTL
    testDiscoveredRockchipFormat();
#endif

    if (g_failures != 0) {
        std::fprintf(stderr, "%d sensor config test(s) failed\n", g_failures);
        return 1;
    }
    std::printf("sensor config tests passed\n");
    return 0;
}
