#include "media_topology_parser.h"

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

cpmedia::camera::DeviceInfo device(const std::string &videoNode)
{
    cpmedia::camera::DeviceInfo info;
    info.videoNode = videoNode;
    return info;
}

const char *kSingleSensor = R"(
- entity 1: m00_b_nvp6158 3-0030 (4 pads, 1 link)
               type V4L2 subdev subtype Sensor flags 0
               pad0: Source
                       [fmt:UYVY8_2X8/1920x1080 field:none]
               pad1: Source
                       [fmt:UYVY8_2X8/1280x720 field:none]
               pad2: Source
                       [fmt:UYVY8_2X8/1920x1080 field:none]
               pad3: Source
                       [fmt:UYVY8_2X8/1920x1080 field:none]
- entity 2: rkcif_mipi_lvds (1 pad, 2 links)
               type Node subtype V4L flags 0
               device node name /dev/video9
               pad0: Sink
                       <- "m00_b_nvp6158 3-0030":3 [ENABLED]
)";

const char *kIntermediateSensor = R"(
- entity 1: m00_b_rn6864m 3-002c (1 pad, 1 link)
               type V4L2 subdev subtype Sensor flags 0
               pad0: Source
                       [fmt:UYVY8_2X8/1920x1080 field:none]
                       -> "csi2_dphy0":0 [ENABLED]
- entity 2: csi2_dphy0 (2 pads, 2 links)
               type V4L2 subdev subtype Unknown flags 0
               pad0: Sink
                       <- "m00_b_rn6864m 3-002c":0 [ENABLED]
               pad1: Source
                       -> "rkcif_mipi_lvds":0 [ENABLED]
- entity 3: rkcif_mipi_lvds (1 pad, 1 link)
               type Node subtype V4L flags 0
               device node name /dev/video8
               pad0: Sink
                       <- "csi2_dphy0":1 [ENABLED]
)";

const char *kUnusedNode = R"(
- entity 1: rkcif_tools_id0 (1 pad, 0 link)
               type Node subtype V4L flags 0
               device node name /dev/video16
               pad0: Sink
)";

void testSingleSensor()
{
    std::vector<cpmedia::camera::DeviceInfo> devices{device("/dev/video9")};
    check(cpmedia::camera::detail::parseMediaTopologyText(kSingleSensor, "/dev/media1", &devices),
          "single sensor topology parses");
    check(devices.size() == 1, "one device");
    check(devices[0].captureEnabled, "capture enabled");
    check(devices[0].mediaNode == "/dev/media1", "media node recorded");
    check(devices[0].sensorEntity == "m00_b_nvp6158 3-0030", "sensor entity resolved");
    check(devices[0].sensorPad == 3, "sensor pad resolved from the enabled link");
    check(devices[0].mbusFormat == "UYVY8_2X8", "sensor bus format resolved");
}

void testIntermediateSensor()
{
    std::vector<cpmedia::camera::DeviceInfo> devices{device("/dev/video8")};
    check(cpmedia::camera::detail::parseMediaTopologyText(kIntermediateSensor, "/dev/media0",
                                                          &devices),
          "intermediate topology parses");
    check(devices[0].captureEnabled, "intermediate capture enabled");
    check(devices[0].sensorEntity == "m00_b_rn6864m 3-002c", "sensor found behind dphy");
    check(devices[0].sensorPad == 0, "intermediate sensor pad");
    check(devices[0].mbusFormat == "UYVY8_2X8", "intermediate bus format");
}

void testUnusedNode()
{
    std::vector<cpmedia::camera::DeviceInfo> devices{device("/dev/video16")};
    check(cpmedia::camera::detail::parseMediaTopologyText(kUnusedNode, "/dev/media0", &devices),
          "unused node topology parses");
    check(!devices[0].captureEnabled, "node without enabled upstream link is not usable");
    check(!devices[0].isUsable(), "unused node is not usable");
}

void testEmptyInput()
{
    std::vector<cpmedia::camera::DeviceInfo> devices{device("/dev/video0")};
    check(!cpmedia::camera::detail::parseMediaTopologyText("", "/dev/media0", &devices),
          "empty topology rejected");
    check(!devices[0].captureEnabled, "empty topology leaves node unchanged");
}

} // namespace

int main()
{
    testSingleSensor();
    testIntermediateSensor();
    testUnusedNode();
    testEmptyInput();

    if (g_failures != 0) {
        std::fprintf(stderr, "%d topology test(s) failed\n", g_failures);
        return 1;
    }
    std::printf("topology tests passed\n");
    return 0;
}
