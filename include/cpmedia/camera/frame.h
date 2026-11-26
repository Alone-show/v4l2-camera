#ifndef CPMEDIA_CAMERA_FRAME_H
#define CPMEDIA_CAMERA_FRAME_H

#include "cpmedia/camera/export.h"

#include <cstdint>
#include <memory>

namespace cpmedia {
namespace camera {

namespace detail {
struct FrameState;
class FrameFactory;
class VideoSourceImpl;
} // namespace detail

// Reference-counted handle to one captured frame.
//
// Copy mode: data() points at a tightly packed NV12 buffer owned by the SDK
// (stride() == width()). Zero-copy mode: dmaBufFd() refers to the exported
// buffer and data() is null.
//
// The handle is safe to copy and to move between threads. The underlying
// driver buffer (zero-copy) or copy is released when the last handle referring
// to it is destroyed, or earlier through release().
//
// Zero-copy handles must not outlive VideoSource::stop(): the exported fd is
// closed with the source. Drop zero-copy frames (or the preview widget's
// cached frames) before stopping. Copy-mode data() stays valid for the
// lifetime of the handle.
class CPMEDIA_CAMERA_API Frame
{
public:
    Frame() noexcept = default;
    ~Frame() = default;
    Frame(const Frame &) noexcept = default;
    Frame &operator=(const Frame &) noexcept = default;
    Frame(Frame &&) noexcept = default;
    Frame &operator=(Frame &&) noexcept = default;

    bool isValid() const noexcept { return static_cast<bool>(m_state); }

    int width() const noexcept;
    int height() const noexcept;
    unsigned int stride() const noexcept;
    const std::uint8_t *data() const noexcept;
    int dmaBufFd() const noexcept;
    bool isZeroCopy() const noexcept;

    // Identifies the VideoSource run that produced the frame and the driver
    // buffer slot. Consumers that cache GPU resources (EGLImage) should key
    // their cache on (streamGeneration, bufferIndex).
    std::uint64_t streamGeneration() const noexcept;
    int bufferIndex() const noexcept;

    // Drops this handle. Other copies stay valid.
    void release() noexcept { m_state.reset(); }

private:
    explicit Frame(std::shared_ptr<detail::FrameState> state) noexcept;

    std::shared_ptr<detail::FrameState> m_state;

    friend class detail::FrameFactory;
    friend class detail::VideoSourceImpl;
};

} // namespace camera
} // namespace cpmedia

#endif // CPMEDIA_CAMERA_FRAME_H
