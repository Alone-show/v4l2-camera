#ifndef CPMEDIA_CAMERA_INTERNAL_FRAME_STATE_H
#define CPMEDIA_CAMERA_INTERNAL_FRAME_STATE_H

#include "cpmedia/camera/frame.h"

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

namespace cpmedia {
namespace camera {
namespace detail {

// Shared state behind a Frame handle. The destructor returns the driver buffer
// / frees the copy once the last handle is gone.
struct FrameState {
    int width = 0;
    int height = 0;
    unsigned int stride = 0;
    const std::uint8_t *data = nullptr;
    int fd = -1;
    bool zeroCopy = false;
    std::uint64_t generation = 0;
    int bufferIndex = -1;

    // Copy-mode storage. `data` points into this vector.
    std::vector<std::uint8_t> owned;

    // Invoked exactly once, when the last reference is dropped.
    std::function<void()> releaseFn;

    ~FrameState()
    {
        if (releaseFn) {
            releaseFn();
        }
    }
};

class FrameFactory
{
public:
    static Frame create(std::shared_ptr<FrameState> state)
    {
        return Frame(std::move(state));
    }
};

} // namespace detail
} // namespace camera
} // namespace cpmedia

#endif // CPMEDIA_CAMERA_INTERNAL_FRAME_STATE_H
