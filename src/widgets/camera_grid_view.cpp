#include "cpmedia/camera/camera_grid_view.h"

#include "cpmedia/camera/camera_session.h"

#include <QOpenGLShaderProgram>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <vector>

// EGL is included after Qt: the X11 headers it drags in define macros such as
// None/Status/Bool that clash with Qt's own declarations.
#include <EGL/egl.h>
#include <EGL/eglext.h>

#ifndef DRM_FORMAT_NV12
#define DRM_FORMAT_NV12 0x3231564E
#endif

// Not defined by the desktop GL headers; the token is shared by ES2 drivers.
#ifndef GL_TEXTURE_EXTERNAL_OES
#define GL_TEXTURE_EXTERNAL_OES 0x8D65
#endif

namespace cpmedia {
namespace camera {

namespace {

typedef EGLImageKHR (*CreateImageFn)(EGLDisplay, EGLContext, EGLenum, EGLClientBuffer,
                                     const EGLint *);
typedef EGLBoolean (*DestroyImageFn)(EGLDisplay, EGLImageKHR);
typedef void (*ImageTargetFn)(GLenum, void *);

constexpr char kVertexShader[] = R"(
attribute vec2 position;
attribute vec2 texCoord;
varying vec2 textureCoord;
void main()
{
    gl_Position = vec4(position, 0.0, 1.0);
    textureCoord = texCoord;
}
)";

constexpr char kFragmentShaderCpu[] = R"(
precision mediump float;
varying vec2 textureCoord;
uniform sampler2D yTexture;
uniform sampler2D uvTexture;
void main()
{
    float y = texture2D(yTexture, textureCoord).r;
    vec2 uv = texture2D(uvTexture, textureCoord).ra;

    float yc = (y - 16.0 / 255.0) * (255.0 / 219.0);
    float u = (uv.x - 128.0 / 255.0) * (255.0 / 224.0);
    float v = (uv.y - 128.0 / 255.0) * (255.0 / 224.0);

    float r = yc + 1.5748 * v;
    float g = yc - 0.1873 * u - 0.4681 * v;
    float b = yc + 1.8556 * u;
    gl_FragColor = vec4(r, g, b, 1.0);
}
)";

// The Mali external-texture sampler converts NV12 -> RGB for us.
constexpr char kFragmentShaderExt[] = R"(
#extension GL_OES_EGL_image_external : require
precision mediump float;
varying vec2 textureCoord;
uniform samplerExternalOES extTexture;
void main()
{
    gl_FragColor = texture2D(extTexture, textureCoord);
}
)";

constexpr GLfloat kVertices[] = {
    -1.0F, -1.0F, 0.0F, 1.0F,
     1.0F, -1.0F, 1.0F, 1.0F,
    -1.0F,  1.0F, 0.0F, 0.0F,
     1.0F,  1.0F, 1.0F, 0.0F,
};

} // namespace

struct CameraGridView::ChannelGl {
    unsigned int yTexture = 0;
    unsigned int uvTexture = 0;
    int textureWidth = 0;
    int textureHeight = 0;

    std::vector<unsigned int> extTextures;
    std::vector<void *> extImages;
    std::vector<std::uint64_t> extGeneration;
    std::vector<int> extFds;
};

CameraGridView::CameraGridView(QWidget *parent)
    : QOpenGLWidget(parent)
{
    setMinimumSize(320, 180);
    syncChannels();
}

CameraGridView::~CameraGridView()
{
    if (m_session != nullptr) {
        m_session->setFrameCallback(nullptr);
    }
    if (context() != nullptr) {
        makeCurrent();
        resetGlResources();
        doneCurrent();
    }
}

void CameraGridView::syncChannels()
{
    int required = channelCount();
    if (m_session != nullptr) {
        required = std::max(required, m_session->channelCount());
    }
    while (static_cast<int>(m_channels.size()) < required) {
        m_channels.push_back(std::unique_ptr<ChannelGl>(new ChannelGl));
    }

    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_pending.size() < m_channels.size()) {
        m_pending.resize(m_channels.size());
        m_last.resize(m_channels.size());
    }
}

void CameraGridView::setSession(CameraSession *session)
{
    if (m_session == session) {
        return;
    }
    if (m_session != nullptr) {
        m_session->setFrameCallback(nullptr);
    }

    m_session = session;
    syncChannels();

    if (m_session != nullptr) {
        m_session->setFrameCallback([this](int channel, Frame frame) {
            onFrame(channel, std::move(frame));
        });
    }
    update();
}

void CameraGridView::setGrid(int columns, int rows)
{
    if (columns < 1 || rows < 1) {
        return;
    }
    if (columns == m_columns && rows == m_rows) {
        return;
    }
    m_columns = columns;
    m_rows = rows;
    syncChannels();
    clear();
}

void CameraGridView::clear()
{
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        for (Frame &frame : m_pending) {
            frame.release();
        }
        for (Frame &frame : m_last) {
            frame.release();
        }
    }
    m_glReset.store(true);
    update();
}

void CameraGridView::onFrame(int channel, Frame frame)
{
    if (channel < 0) {
        return;
    }

    {
        std::lock_guard<std::mutex> lock(m_mutex);
        const std::size_t required = static_cast<std::size_t>(channel) + 1;
        if (m_pending.size() < required) {
            m_pending.resize(required);
            m_last.resize(required);
        }
        m_pending[static_cast<std::size_t>(channel)] = std::move(frame);
    }
    scheduleUpdate();
}

void CameraGridView::scheduleUpdate()
{
    bool expected = false;
    if (!m_updateQueued.compare_exchange_strong(expected, true)) {
        return;
    }
    QMetaObject::invokeMethod(this, [this] {
        m_updateQueued.store(false);
        update();
    }, Qt::QueuedConnection);
}

void CameraGridView::resetGlResources()
{
    for (const std::unique_ptr<ChannelGl> &channel : m_channels) {
        destroyChannelGl(*channel);
    }
}

void CameraGridView::destroyChannelGl(ChannelGl &channel)
{
    if (channel.yTexture != 0) {
        glDeleteTextures(1, &channel.yTexture);
        channel.yTexture = 0;
    }
    if (channel.uvTexture != 0) {
        glDeleteTextures(1, &channel.uvTexture);
        channel.uvTexture = 0;
    }
    channel.textureWidth = 0;
    channel.textureHeight = 0;

    for (unsigned int texture : channel.extTextures) {
        if (texture != 0) {
            glDeleteTextures(1, &texture);
        }
    }
    if (m_destroyImage != nullptr && m_eglDisplay != nullptr) {
        DestroyImageFn destroy = reinterpret_cast<DestroyImageFn>(m_destroyImage);
        for (void *image : channel.extImages) {
            if (image != nullptr) {
                destroy(reinterpret_cast<EGLDisplay>(m_eglDisplay),
                        reinterpret_cast<EGLImageKHR>(image));
            }
        }
    }
    channel.extTextures.clear();
    channel.extImages.clear();
    channel.extGeneration.clear();
    channel.extFds.clear();
}

void CameraGridView::initializeGL()
{
    initializeOpenGLFunctions();

    m_programCpu = new QOpenGLShaderProgram(this);
    m_programCpu->addShaderFromSourceCode(QOpenGLShader::Vertex, kVertexShader);
    m_programCpu->addShaderFromSourceCode(QOpenGLShader::Fragment, kFragmentShaderCpu);
    m_programCpu->bindAttributeLocation("position", 0);
    m_programCpu->bindAttributeLocation("texCoord", 1);
    m_programCpu->link();

    m_programExt = new QOpenGLShaderProgram(this);
    m_programExt->addShaderFromSourceCode(QOpenGLShader::Vertex, kVertexShader);
    m_programExt->addShaderFromSourceCode(QOpenGLShader::Fragment, kFragmentShaderExt);
    m_programExt->bindAttributeLocation("position", 0);
    m_programExt->bindAttributeLocation("texCoord", 1);
    m_programExt->link();

    m_eglDisplay = reinterpret_cast<void *>(eglGetCurrentDisplay());
    m_createImage = reinterpret_cast<void *>(eglGetProcAddress("eglCreateImageKHR"));
    m_destroyImage = reinterpret_cast<void *>(eglGetProcAddress("eglDestroyImageKHR"));
    m_imageTargetTexture =
        reinterpret_cast<void *>(eglGetProcAddress("glEGLImageTargetTexture2DOES"));
}

void CameraGridView::ensureCpuTextures(ChannelGl &channel, const Frame &frame)
{
    const int width = frame.width();
    const int height = frame.height();
    if (channel.textureWidth == width && channel.textureHeight == height
        && channel.yTexture != 0 && channel.uvTexture != 0) {
        return;
    }

    if (channel.yTexture == 0) {
        glGenTextures(1, &channel.yTexture);
        glBindTexture(GL_TEXTURE_2D, channel.yTexture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    if (channel.uvTexture == 0) {
        glGenTextures(1, &channel.uvTexture);
        glBindTexture(GL_TEXTURE_2D, channel.uvTexture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }

    glBindTexture(GL_TEXTURE_2D, channel.yTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE, width, height, 0, GL_LUMINANCE, GL_UNSIGNED_BYTE,
                 nullptr);
    glBindTexture(GL_TEXTURE_2D, channel.uvTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE_ALPHA, width / 2, height / 2, 0,
                 GL_LUMINANCE_ALPHA, GL_UNSIGNED_BYTE, nullptr);

    channel.textureWidth = width;
    channel.textureHeight = height;
}

bool CameraGridView::ensureExtTexture(ChannelGl &channel, const Frame &frame)
{
    const int bufferIndex = frame.bufferIndex();
    const int fd = frame.dmaBufFd();
    const std::uint64_t generation = frame.streamGeneration();
    if (bufferIndex < 0 || fd < 0) {
        return false;
    }
    if (m_createImage == nullptr || m_imageTargetTexture == nullptr || m_eglDisplay == nullptr) {
        return false;
    }

    const std::size_t size = static_cast<std::size_t>(bufferIndex) + 1;
    if (channel.extTextures.size() < size) {
        channel.extTextures.resize(size, 0);
        channel.extImages.resize(size, nullptr);
        channel.extGeneration.resize(size, 0);
        channel.extFds.resize(size, -1);
    }

    if (channel.extImages[static_cast<std::size_t>(bufferIndex)] != nullptr
        && channel.extGeneration[static_cast<std::size_t>(bufferIndex)] == generation
        && channel.extFds[static_cast<std::size_t>(bufferIndex)] == fd) {
        return true;
    }

    if (channel.extImages[static_cast<std::size_t>(bufferIndex)] != nullptr) {
        if (m_destroyImage != nullptr) {
            DestroyImageFn destroy = reinterpret_cast<DestroyImageFn>(m_destroyImage);
            destroy(reinterpret_cast<EGLDisplay>(m_eglDisplay),
                    reinterpret_cast<EGLImageKHR>(
                        channel.extImages[static_cast<std::size_t>(bufferIndex)]));
        }
        channel.extImages[static_cast<std::size_t>(bufferIndex)] = nullptr;
    }

    const unsigned int uvOffset = frame.stride() * static_cast<unsigned int>(frame.height());
    EGLint attributes[] = {
        EGL_WIDTH, frame.width(),
        EGL_HEIGHT, frame.height(),
        EGL_LINUX_DRM_FOURCC_EXT, DRM_FORMAT_NV12,
        EGL_DMA_BUF_PLANE0_FD_EXT, fd,
        EGL_DMA_BUF_PLANE0_OFFSET_EXT, 0,
        EGL_DMA_BUF_PLANE0_PITCH_EXT, static_cast<EGLint>(frame.stride()),
        EGL_DMA_BUF_PLANE1_FD_EXT, fd,
        EGL_DMA_BUF_PLANE1_OFFSET_EXT, static_cast<EGLint>(uvOffset),
        EGL_DMA_BUF_PLANE1_PITCH_EXT, static_cast<EGLint>(frame.stride()),
        EGL_NONE};

    CreateImageFn createImage = reinterpret_cast<CreateImageFn>(m_createImage);
    EGLImageKHR image = createImage(reinterpret_cast<EGLDisplay>(m_eglDisplay), EGL_NO_CONTEXT,
                                    EGL_LINUX_DMA_BUF_EXT,
                                    static_cast<EGLClientBuffer>(nullptr), attributes);
    if (image == EGL_NO_IMAGE_KHR) {
        return false;
    }

    if (channel.extTextures[static_cast<std::size_t>(bufferIndex)] == 0) {
        glGenTextures(1, &channel.extTextures[static_cast<std::size_t>(bufferIndex)]);
    }
    glBindTexture(GL_TEXTURE_EXTERNAL_OES,
                  channel.extTextures[static_cast<std::size_t>(bufferIndex)]);
    glTexParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    ImageTargetFn imageTarget = reinterpret_cast<ImageTargetFn>(m_imageTargetTexture);
    imageTarget(GL_TEXTURE_EXTERNAL_OES, image);

    channel.extImages[static_cast<std::size_t>(bufferIndex)] = reinterpret_cast<void *>(image);
    channel.extGeneration[static_cast<std::size_t>(bufferIndex)] = generation;
    channel.extFds[static_cast<std::size_t>(bufferIndex)] = fd;
    return true;
}

void CameraGridView::paintGL()
{
    if (m_glReset.exchange(false)) {
        resetGlResources();
    }

    glClearColor(0.05F, 0.05F, 0.05F, 1.0F);
    glClear(GL_COLOR_BUFFER_BIT);

    if (m_programCpu == nullptr || m_programExt == nullptr) {
        return;
    }

    const qreal dpr = devicePixelRatioF();
    const int surfaceWidth = qRound(width() * dpr);
    const int surfaceHeight = qRound(height() * dpr);
    if (surfaceWidth <= 0 || surfaceHeight <= 0) {
        return;
    }
    const int tileWidth = surfaceWidth / m_columns;
    const int tileHeight = surfaceHeight / m_rows;
    if (tileWidth <= 0 || tileHeight <= 0) {
        return;
    }

    const int cells = std::min(static_cast<int>(m_channels.size()), m_columns * m_rows);
    for (int i = 0; i < cells; ++i) {
        Frame frame;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            if (i < static_cast<int>(m_pending.size()) && m_pending[static_cast<std::size_t>(i)].isValid()) {
                frame = m_pending[static_cast<std::size_t>(i)];
                m_pending[static_cast<std::size_t>(i)] = Frame();
                m_last[static_cast<std::size_t>(i)] = frame;
            } else if (i < static_cast<int>(m_last.size())) {
                frame = m_last[static_cast<std::size_t>(i)];
            }
        }

        if (!frame.isValid() || frame.width() <= 0 || frame.height() <= 0) {
            continue;
        }

        const int column = i % m_columns;
        const int row = i / m_columns;
        const int tileX = column * tileWidth;
        const int tileY = surfaceHeight - (row + 1) * tileHeight;

        const qreal imageAspect = qreal(frame.width()) / frame.height();
        const qreal tileAspect = qreal(tileWidth) / tileHeight;
        int viewportWidth;
        int viewportHeight;
        if (tileAspect > imageAspect) {
            viewportHeight = tileHeight;
            viewportWidth = qRound(tileHeight * imageAspect);
        } else {
            viewportWidth = tileWidth;
            viewportHeight = qRound(tileWidth / imageAspect);
        }
        glViewport(tileX + (tileWidth - viewportWidth) / 2,
                   tileY + (tileHeight - viewportHeight) / 2, viewportWidth, viewportHeight);

        if (frame.isZeroCopy()) {
            if (!ensureExtTexture(*m_channels[static_cast<std::size_t>(i)], frame)) {
                continue;
            }
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_EXTERNAL_OES,
                          m_channels[static_cast<std::size_t>(i)]
                              ->extTextures[static_cast<std::size_t>(frame.bufferIndex())]);
            m_programExt->bind();
            m_programExt->setUniformValue("extTexture", 0);
        } else {
            ensureCpuTextures(*m_channels[static_cast<std::size_t>(i)], frame);
            const std::uint8_t *data = frame.data();
            const int ySize = frame.width() * frame.height();

            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, m_channels[static_cast<std::size_t>(i)]->yTexture);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, frame.width(), frame.height(), GL_LUMINANCE,
                            GL_UNSIGNED_BYTE, data);

            glActiveTexture(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_2D, m_channels[static_cast<std::size_t>(i)]->uvTexture);
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, frame.width() / 2, frame.height() / 2,
                            GL_LUMINANCE_ALPHA, GL_UNSIGNED_BYTE, data + ySize);

            m_programCpu->bind();
            m_programCpu->setUniformValue("yTexture", 0);
            m_programCpu->setUniformValue("uvTexture", 1);
        }

        QOpenGLShaderProgram *program = frame.isZeroCopy() ? m_programExt : m_programCpu;
        program->enableAttributeArray(0);
        program->enableAttributeArray(1);
        program->setAttributeArray(0, GL_FLOAT, kVertices, 2, 4 * sizeof(GLfloat));
        program->setAttributeArray(1, GL_FLOAT, kVertices + 2, 2, 4 * sizeof(GLfloat));
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        program->disableAttributeArray(0);
        program->disableAttributeArray(1);
        program->release();
    }
}

} // namespace camera
} // namespace cpmedia
