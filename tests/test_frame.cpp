#include "cpmedia/camera/frame.h"

#include "frame_state.h"

#include <cstdint>
#include <cstdio>
#include <memory>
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

void testReferenceCounting()
{
    int released = 0;

    auto state = std::make_shared<cpmedia::camera::detail::FrameState>();
    state->width = 640;
    state->height = 480;
    state->stride = 640;
    state->owned.resize(640 * 480 * 3 / 2);
    state->data = state->owned.data();
    state->bufferIndex = 2;
    state->generation = 7;
    state->releaseFn = [&released] { ++released; };

    cpmedia::camera::Frame frame = cpmedia::camera::detail::FrameFactory::create(state);
    cpmedia::camera::Frame copy = frame;
    state.reset();

    check(frame.isValid(), "frame is valid");
    check(frame.width() == 640 && frame.height() == 480, "frame dimensions");
    check(frame.stride() == 640, "frame stride");
    check(frame.data() == copy.data(), "copies share the buffer");
    check(frame.bufferIndex() == 2, "buffer index");
    check(frame.streamGeneration() == 7, "stream generation");
    check(!frame.isZeroCopy(), "copy mode frame");

    frame.release();
    check(!frame.isValid(), "released handle is invalid");
    check(copy.isValid(), "other handle stays valid");
    check(released == 0, "buffer not released while a handle is alive");

    copy.release();
    check(released == 1, "buffer released with the last handle");
}

void testScopeLifetime()
{
    int released = 0;
    {
        auto state = std::make_shared<cpmedia::camera::detail::FrameState>();
        state->releaseFn = [&released] { ++released; };
        cpmedia::camera::Frame frame = cpmedia::camera::detail::FrameFactory::create(state);
        check(released == 0, "not released while frame is alive");
    }
    check(released == 1, "released when the last handle leaves scope");
}

void testInvalidFrame()
{
    cpmedia::camera::Frame frame;
    check(!frame.isValid(), "default frame is invalid");
    check(frame.width() == 0 && frame.height() == 0, "default frame dimensions");
    check(frame.data() == nullptr, "default frame has no data");
    check(frame.dmaBufFd() == -1, "default frame has no dma-buf fd");
}

} // namespace

int main()
{
    testReferenceCounting();
    testScopeLifetime();
    testInvalidFrame();

    if (g_failures != 0) {
        std::fprintf(stderr, "%d frame test(s) failed\n", g_failures);
        return 1;
    }
    std::printf("frame tests passed\n");
    return 0;
}
