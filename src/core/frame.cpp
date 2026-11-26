#include "cpmedia/camera/frame.h"

#include "frame_state.h"

namespace cpmedia {
namespace camera {

Frame::Frame(std::shared_ptr<detail::FrameState> state) noexcept
    : m_state(std::move(state))
{
}

int Frame::width() const noexcept
{
    return m_state ? m_state->width : 0;
}

int Frame::height() const noexcept
{
    return m_state ? m_state->height : 0;
}

unsigned int Frame::stride() const noexcept
{
    return m_state ? m_state->stride : 0;
}

const std::uint8_t *Frame::data() const noexcept
{
    return m_state ? m_state->data : nullptr;
}

int Frame::dmaBufFd() const noexcept
{
    return m_state ? m_state->fd : -1;
}

bool Frame::isZeroCopy() const noexcept
{
    return m_state && m_state->zeroCopy;
}

std::uint64_t Frame::streamGeneration() const noexcept
{
    return m_state ? m_state->generation : 0;
}

int Frame::bufferIndex() const noexcept
{
    return m_state ? m_state->bufferIndex : -1;
}

} // namespace camera
} // namespace cpmedia
