#pragma once

#include <string>
#include <vector>

namespace v4l {
namespace camera {
namespace detail {

#if defined(__ANDROID__) || defined(V4L_CAM_TEST_ANDROID_MEDIA_CTL)
inline constexpr char kMediaCtlExecutable[] = "/vendor/bin/media-ctl";
inline constexpr char kDefaultMbusFormat[] = "UYVY2X8";
inline constexpr char kMediaCtlFieldOption[] = "";
#else
inline constexpr char kMediaCtlExecutable[] = "media-ctl";
inline constexpr char kDefaultMbusFormat[] = "UYVY8_2X8";
inline constexpr char kMediaCtlFieldOption[] = " field:none";
#endif

inline std::vector<std::string> mediaCtlCommand(const std::string &node)
{
#if defined(__ANDROID__) || defined(V4L_CAM_TEST_ANDROID_MEDIA_CTL)
    return {"/system/xbin/su", "0", kMediaCtlExecutable, "-d", node};
#else
    return {kMediaCtlExecutable, "-d", node};
#endif
}

} // namespace detail
} // namespace camera
} // namespace v4l
