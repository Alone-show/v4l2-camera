#ifndef V4L_CAM_INTERNAL_PROCESS_H
#define V4L_CAM_INTERNAL_PROCESS_H

#include <string>
#include <vector>

namespace v4l {
namespace camera {
namespace detail {

struct ProcessResult {
    bool started = false;
    bool timedOut = false;
    int exitCode = -1;
    std::string out;
    std::string err;
};

// Runs a child process without a shell. `argv[0]` is resolved through PATH.
// Captures stdout and stderr; kills the child on timeout.
ProcessResult runProcess(const std::vector<std::string> &argv, int timeoutMs);

} // namespace detail
} // namespace camera
} // namespace v4l

#endif // V4L_CAM_INTERNAL_PROCESS_H
