#include "v4l/camera/video_source.h"

#include "v4l/camera/log.h"
#include "frame_state.h"

#include <atomic>
#include <cerrno>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <fcntl.h>
#include <linux/videodev2.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

namespace v4l {
namespace camera {

namespace detail {

namespace {

constexpr int kPollTimeoutMs = 1000;
constexpr int kMaxBufferCount = 32;
std::atomic<std::uint64_t> g_streamGeneration{0};

bool xioctl(int fd, unsigned long request, void *arg)
{
    int r;
    do {
        r = ::ioctl(fd, request, arg);
    } while (r == -1 && errno == EINTR);
    return r != -1;
}

std::string errnoString()
{
    return std::string(std::strerror(errno));
}

} // namespace

class VideoSourceImpl : public std::enable_shared_from_this<VideoSourceImpl>
{
public:
    ~VideoSourceImpl() { stop(); }

    void setFrameCallback(VideoSource::FrameCallback callback)
    {
        std::lock_guard<std::mutex> lock(m_callbackMutex);
        m_frameCallback = std::move(callback);
    }

    void setErrorCallback(VideoSource::ErrorCallback callback)
    {
        std::lock_guard<std::mutex> lock(m_callbackMutex);
        m_errorCallback = std::move(callback);
    }

    bool start(const std::string &devicePath, const CaptureConfig &config);
    void stop();

    bool isRunning() const noexcept { return m_running.load(); }
    int width() const noexcept { return m_width.load(); }
    int height() const noexcept { return m_height.load(); }
    bool isZeroCopy() const noexcept { return m_zeroCopy.load(); }
    std::uint64_t streamGeneration() const noexcept { return m_generation.load(); }

    ChannelStats stats() const
    {
        ChannelStats result;
        result.frames = m_frames.load();
        result.dropped = m_dropped.load();
        result.width = m_width.load();
        result.height = m_height.load();
        result.zeroCopy = m_zeroCopy.load();
        result.state = m_running.load() ? ChannelState::Streaming : ChannelState::Stopped;
        return result;
    }

private:
    struct Buffer {
        void *start = nullptr;
        std::size_t length = 0;
        int fd = -1;
    };

    bool configure(const std::string &devicePath, const CaptureConfig &config, bool dmabuf,
                   Error *error);
    void teardownLocked();
    void captureLoop(bool dmabuf);
    void queueBuffer(int index, std::uint64_t generation = 0);
    void reportError(const Error &error);
    VideoSource::FrameCallback frameCallback() const;

    mutable std::mutex m_lifecycleMutex;
    mutable std::mutex m_ioMutex;
    mutable std::mutex m_callbackMutex;

    std::thread m_thread;
    std::atomic_bool m_running{false};
    std::atomic_bool m_zeroCopy{false};
    std::atomic<int> m_width{0};
    std::atomic<int> m_height{0};
    std::atomic<int> m_frames{0};
    std::atomic<int> m_dropped{0};
    std::atomic<std::uint64_t> m_generation{0};

    int m_fd = -1;
    unsigned int m_stride = 0;
    std::vector<Buffer> m_buffers;

    VideoSource::FrameCallback m_frameCallback;
    VideoSource::ErrorCallback m_errorCallback;
};

bool VideoSourceImpl::start(const std::string &devicePath, const CaptureConfig &config)
{
    if (devicePath.empty() || !config.isValid()) {
        reportError({ErrorCode::InvalidArgument, "Invalid capture configuration"});
        return false;
    }

    std::lock_guard<std::mutex> lock(m_lifecycleMutex);
    teardownLocked();

    Error lastError;
    bool ok = false;
    switch (config.bufferMode) {
    case BufferMode::ZeroCopy:
        ok = configure(devicePath, config, true, &lastError);
        break;
    case BufferMode::Copy:
        ok = configure(devicePath, config, false, &lastError);
        break;
    case BufferMode::Auto:
        ok = configure(devicePath, config, true, &lastError);
        if (!ok) {
            logMessage(LogLevel::Debug,
                       "dma-buf import unavailable for " + devicePath + ", falling back to copy");
            teardownLocked();
            ok = configure(devicePath, config, false, &lastError);
        }
        break;
    }

    if (!ok) {
        teardownLocked();
        reportError(lastError);
        return false;
    }

    m_generation.store(g_streamGeneration.fetch_add(1) + 1);
    m_running.store(true);
    const bool zeroCopy = m_zeroCopy.load();
    m_thread = std::thread(&VideoSourceImpl::captureLoop, this, zeroCopy);
    return true;
}

void VideoSourceImpl::stop()
{
    std::lock_guard<std::mutex> lock(m_lifecycleMutex);
    teardownLocked();
}

bool VideoSourceImpl::configure(const std::string &devicePath, const CaptureConfig &config,
                                bool dmabuf, Error *error)
{
    auto fail = [error](ErrorCode code, const std::string &message) {
        if (error != nullptr) {
            *error = {code, message};
        }
        return false;
    };

    m_zeroCopy.store(dmabuf);
    m_frames.store(0);
    m_dropped.store(0);

    m_fd = ::open(devicePath.c_str(), O_RDWR | O_NONBLOCK, 0);
    if (m_fd < 0) {
        return fail(ErrorCode::DeviceOpenFailed,
                    "Cannot open " + devicePath + ": " + errnoString());
    }

    v4l2_capability cap;
    std::memset(&cap, 0, sizeof(cap));
    if (!xioctl(m_fd, VIDIOC_QUERYCAP, &cap)) {
        return fail(ErrorCode::DeviceCapability, "VIDIOC_QUERYCAP failed: " + errnoString());
    }
    const bool streaming = (cap.capabilities & V4L2_CAP_STREAMING) != 0;
    const bool capture = (cap.capabilities & V4L2_CAP_VIDEO_CAPTURE_MPLANE) != 0;
    if (!streaming || !capture) {
        return fail(ErrorCode::DeviceCapability,
                    "Device " + devicePath
                        + " does not support V4L2 multi-planar streaming capture");
    }

    v4l2_format fmt;
    std::memset(&fmt, 0, sizeof(fmt));
    fmt.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    fmt.fmt.pix_mp.width = static_cast<unsigned int>(config.width);
    fmt.fmt.pix_mp.height = static_cast<unsigned int>(config.height);
    fmt.fmt.pix_mp.pixelformat = V4L2_PIX_FMT_NV12;
    fmt.fmt.pix_mp.field = V4L2_FIELD_NONE;
    if (!xioctl(m_fd, VIDIOC_S_FMT, &fmt)) {
        return fail(ErrorCode::FormatUnsupported, "VIDIOC_S_FMT failed: " + errnoString());
    }

    if (fmt.fmt.pix_mp.pixelformat != V4L2_PIX_FMT_NV12
        || static_cast<int>(fmt.fmt.pix_mp.width) != config.width
        || static_cast<int>(fmt.fmt.pix_mp.height) != config.height
        || fmt.fmt.pix_mp.num_planes != 1) {
        return fail(ErrorCode::FormatUnsupported,
                    "Device did not accept " + std::to_string(config.width) + "x"
                        + std::to_string(config.height) + " NV12 format");
    }

    const v4l2_plane_pix_format &plane = fmt.fmt.pix_mp.plane_fmt[0];
    const std::size_t expectedSize =
        static_cast<std::size_t>(config.width) * config.height * 3 / 2;
    if (plane.bytesperline < static_cast<unsigned int>(config.width)
        || plane.sizeimage < expectedSize) {
        return fail(ErrorCode::FormatUnsupported,
                    "Unexpected NV12 buffer geometry: bytesperline="
                        + std::to_string(plane.bytesperline) + " sizeimage="
                        + std::to_string(plane.sizeimage));
    }

    m_width.store(config.width);
    m_height.store(config.height);
    m_stride = plane.bytesperline;

    int bufferCount = config.bufferCount;
    if (bufferCount < 2) {
        bufferCount = 2;
    }
    if (bufferCount > kMaxBufferCount) {
        bufferCount = kMaxBufferCount;
    }

    v4l2_requestbuffers req;
    std::memset(&req, 0, sizeof(req));
    req.count = static_cast<unsigned int>(bufferCount);
    req.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    req.memory = V4L2_MEMORY_MMAP;
    if (!xioctl(m_fd, VIDIOC_REQBUFS, &req)) {
        return fail(ErrorCode::BufferSetupFailed, "VIDIOC_REQBUFS failed: " + errnoString());
    }
    if (req.count < 2) {
        return fail(ErrorCode::BufferSetupFailed, "Driver returned fewer than two buffers");
    }

    m_buffers.resize(req.count);
    for (unsigned int i = 0; i < req.count; ++i) {
        v4l2_buffer buf;
        v4l2_plane planes[1];
        std::memset(&buf, 0, sizeof(buf));
        std::memset(planes, 0, sizeof(planes));
        buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
        buf.memory = V4L2_MEMORY_MMAP;
        buf.index = i;
        buf.length = 1;
        buf.m.planes = planes;
        if (!xioctl(m_fd, VIDIOC_QUERYBUF, &buf)) {
            return fail(ErrorCode::BufferSetupFailed,
                        "VIDIOC_QUERYBUF failed: " + errnoString());
        }

        if (dmabuf) {
            v4l2_exportbuffer exp;
            std::memset(&exp, 0, sizeof(exp));
            exp.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
            exp.index = i;
            exp.plane = 0;
            exp.flags = O_CLOEXEC;
            if (!xioctl(m_fd, VIDIOC_EXPBUF, &exp)) {
                return fail(ErrorCode::BufferSetupFailed,
                            "VIDIOC_EXPBUF failed: " + errnoString());
            }
            m_buffers[i].fd = exp.fd;
            m_buffers[i].length = planes[0].length;
        } else {
            void *mapped = ::mmap(nullptr, planes[0].length, PROT_READ | PROT_WRITE, MAP_SHARED,
                                  m_fd, planes[0].m.mem_offset);
            if (mapped == MAP_FAILED) {
                return fail(ErrorCode::BufferSetupFailed, "mmap failed: " + errnoString());
            }
            m_buffers[i].start = mapped;
            m_buffers[i].length = planes[0].length;
        }
    }

    for (unsigned int i = 0; i < req.count; ++i) {
        v4l2_buffer buf;
        v4l2_plane planes[1];
        std::memset(&buf, 0, sizeof(buf));
        std::memset(planes, 0, sizeof(planes));
        buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
        buf.memory = V4L2_MEMORY_MMAP;
        buf.index = i;
        buf.length = 1;
        buf.m.planes = planes;
        if (!xioctl(m_fd, VIDIOC_QBUF, &buf)) {
            return fail(ErrorCode::BufferSetupFailed, "VIDIOC_QBUF failed: " + errnoString());
        }
    }

    v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    if (!xioctl(m_fd, VIDIOC_STREAMON, &type)) {
        return fail(ErrorCode::StreamFailed, "VIDIOC_STREAMON failed: " + errnoString());
    }

    return true;
}

void VideoSourceImpl::teardownLocked()
{
    m_running.store(false);

    if (m_thread.joinable()) {
        m_thread.join();
    }

    std::lock_guard<std::mutex> ioLock(m_ioMutex);
    if (m_fd >= 0) {
        v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
        xioctl(m_fd, VIDIOC_STREAMOFF, &type);
    }

    for (Buffer &buffer : m_buffers) {
        if (buffer.start != nullptr && buffer.start != MAP_FAILED) {
            ::munmap(buffer.start, buffer.length);
        }
        if (buffer.fd >= 0) {
            ::close(buffer.fd);
        }
        buffer.start = nullptr;
        buffer.length = 0;
        buffer.fd = -1;
    }
    m_buffers.clear();

    if (m_fd >= 0) {
        v4l2_requestbuffers req;
        std::memset(&req, 0, sizeof(req));
        req.count = 0;
        req.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
        req.memory = V4L2_MEMORY_MMAP;
        xioctl(m_fd, VIDIOC_REQBUFS, &req);
        ::close(m_fd);
        m_fd = -1;
    }

    m_width.store(0);
    m_height.store(0);
    m_stride = 0;
}

VideoSource::FrameCallback VideoSourceImpl::frameCallback() const
{
    std::lock_guard<std::mutex> lock(m_callbackMutex);
    return m_frameCallback;
}

void VideoSourceImpl::reportError(const Error &error)
{
    if (!error.isError()) {
        return;
    }
    logMessage(LogLevel::Error, error.message);

    VideoSource::ErrorCallback callback;
    {
        std::lock_guard<std::mutex> lock(m_callbackMutex);
        callback = m_errorCallback;
    }
    if (callback) {
        callback(error);
    }
}

void VideoSourceImpl::queueBuffer(int index, std::uint64_t generation)
{
    std::lock_guard<std::mutex> ioLock(m_ioMutex);
    if (generation != 0 && (!m_running.load() || generation != m_generation.load())) {
        return;
    }
    if (m_fd < 0 || index < 0 || index >= static_cast<int>(m_buffers.size())) {
        return;
    }

    v4l2_buffer buf;
    v4l2_plane planes[1];
    std::memset(&buf, 0, sizeof(buf));
    std::memset(planes, 0, sizeof(planes));
    buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    buf.memory = V4L2_MEMORY_MMAP;
    buf.index = static_cast<unsigned int>(index);
    buf.length = 1;
    buf.m.planes = planes;
    xioctl(m_fd, VIDIOC_QBUF, &buf);
}

void VideoSourceImpl::captureLoop(bool dmabuf)
{
    while (m_running.load()) {
        pollfd fds;
        fds.fd = m_fd;
        fds.events = POLLIN;
        fds.revents = 0;
        const int pollResult = ::poll(&fds, 1, kPollTimeoutMs);
        if (pollResult < 0) {
            if (errno == EINTR) {
                continue;
            }
            if (m_running.load()) {
                reportError({ErrorCode::StreamFailed, "poll failed: " + errnoString()});
            }
            break;
        }
        if (pollResult == 0) {
            continue;
        }
        if ((fds.revents & (POLLERR | POLLHUP)) != 0) {
            if (m_running.load()) {
                reportError({ErrorCode::StreamFailed,
                             "Stream error on " + std::to_string(fds.revents)});
            }
            break;
        }
        if ((fds.revents & POLLIN) == 0) {
            continue;
        }

        v4l2_buffer buf;
        v4l2_plane planes[1];
        std::memset(&buf, 0, sizeof(buf));
        std::memset(planes, 0, sizeof(planes));
        buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
        buf.memory = V4L2_MEMORY_MMAP;
        buf.length = 1;
        buf.m.planes = planes;

        if (!xioctl(m_fd, VIDIOC_DQBUF, &buf)) {
            if (errno == EAGAIN) {
                continue;
            }
            if (m_running.load()) {
                reportError({ErrorCode::StreamFailed, "VIDIOC_DQBUF failed: " + errnoString()});
            }
            break;
        }

        const int index = static_cast<int>(buf.index);
        const int width = m_width.load();
        const int height = m_height.load();
        const unsigned int stride = m_stride;
        const VideoSource::FrameCallback callback = frameCallback();

        if (dmabuf) {
            if (!callback) {
                queueBuffer(index);
                m_frames.fetch_add(1);
                m_dropped.fetch_add(1);
                continue;
            }

            auto state = std::make_shared<FrameState>();
            state->width = width;
            state->height = height;
            state->stride = stride;
            state->fd = m_buffers[index].fd;
            state->zeroCopy = true;
            state->generation = m_generation.load();
            state->bufferIndex = index;

            std::weak_ptr<VideoSourceImpl> weak = weak_from_this();
            state->releaseFn = [weak, index, generation = state->generation] {
                if (auto self = weak.lock()) {
                    self->queueBuffer(index, generation);
                }
            };

            m_frames.fetch_add(1);
            callback(FrameFactory::create(std::move(state)));
            continue;
        }

        const Buffer &buffer = m_buffers[index];
        const std::size_t expectedSize =
            static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 3 / 2;
        const std::size_t used = planes[0].bytesused;
        if (buffer.start == nullptr || width <= 0 || height <= 0 || used < expectedSize) {
            queueBuffer(index);
            m_dropped.fetch_add(1);
            continue;
        }

        auto state = std::make_shared<FrameState>();
        state->width = width;
        state->height = height;
        state->generation = m_generation.load();
        state->bufferIndex = index;
        state->owned.resize(expectedSize);

        const std::uint8_t *source = static_cast<const std::uint8_t *>(buffer.start);
        const std::size_t ySize = static_cast<std::size_t>(width) * height;
        if (stride == static_cast<unsigned int>(width)) {
            std::memcpy(state->owned.data(), source, expectedSize);
        } else {
            // Repack NV12 rows so consumers always see stride == width.
            for (int row = 0; row < height; ++row) {
                std::memcpy(state->owned.data() + static_cast<std::size_t>(row) * width,
                            source + static_cast<std::size_t>(row) * stride,
                            static_cast<std::size_t>(width));
            }
            const std::uint8_t *uvSource = source + static_cast<std::size_t>(stride) * height;
            for (int row = 0; row < height / 2; ++row) {
                std::memcpy(state->owned.data() + ySize + static_cast<std::size_t>(row) * width,
                            uvSource + static_cast<std::size_t>(row) * stride,
                            static_cast<std::size_t>(width));
            }
        }
        state->data = state->owned.data();
        state->stride = static_cast<unsigned int>(width);

        // The driver buffer can go straight back: the frame owns a copy.
        queueBuffer(index);

        if (!callback) {
            m_frames.fetch_add(1);
            m_dropped.fetch_add(1);
            continue;
        }

        m_frames.fetch_add(1);
        callback(FrameFactory::create(std::move(state)));
    }

    m_running.store(false);
}

} // namespace detail

VideoSource::VideoSource()
    : m_impl(std::make_shared<detail::VideoSourceImpl>())
{
}

VideoSource::~VideoSource()
{
    if (m_impl) {
        m_impl->stop();
    }
}

bool VideoSource::start(const std::string &devicePath, const CaptureConfig &config)
{
    return m_impl != nullptr && m_impl->start(devicePath, config);
}

void VideoSource::stop()
{
    if (m_impl) {
        m_impl->stop();
    }
}

bool VideoSource::isRunning() const noexcept
{
    return m_impl != nullptr && m_impl->isRunning();
}

int VideoSource::width() const noexcept
{
    return m_impl != nullptr ? m_impl->width() : 0;
}

int VideoSource::height() const noexcept
{
    return m_impl != nullptr ? m_impl->height() : 0;
}

bool VideoSource::isZeroCopy() const noexcept
{
    return m_impl != nullptr && m_impl->isZeroCopy();
}

std::uint64_t VideoSource::streamGeneration() const noexcept
{
    return m_impl != nullptr ? m_impl->streamGeneration() : 0;
}

ChannelStats VideoSource::stats() const
{
    return m_impl != nullptr ? m_impl->stats() : ChannelStats();
}

void VideoSource::setFrameCallback(FrameCallback callback)
{
    if (m_impl) {
        m_impl->setFrameCallback(std::move(callback));
    }
}

void VideoSource::setErrorCallback(ErrorCallback callback)
{
    if (m_impl) {
        m_impl->setErrorCallback(std::move(callback));
    }
}

} // namespace camera
} // namespace v4l
