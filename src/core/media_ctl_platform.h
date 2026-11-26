#pragma once

namespace cpmedia {
namespace camera {
namespace detail {

#if defined(__ANDROID__) || defined(CPMEDIA_TEST_ANDROID_MEDIA_CTL)
inline constexpr char kMediaCtlExecutable[] = "/vendor/bin/media-ctl";
inline constexpr char kDefaultMbusFormat[] = "UYVY2X8";
inline constexpr char kMediaCtlFieldOption[] = "";
#else
inline constexpr char kMediaCtlExecutable[] = "media-ctl";
inline constexpr char kDefaultMbusFormat[] = "UYVY8_2X8";
inline constexpr char kMediaCtlFieldOption[] = " field:none";
#endif

} // namespace detail
} // namespace camera
} // namespace cpmedia
