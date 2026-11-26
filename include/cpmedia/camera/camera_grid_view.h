#ifndef CPMEDIA_CAMERA_GRID_VIEW_H
#define CPMEDIA_CAMERA_GRID_VIEW_H

#include "cpmedia/camera/export.h"
#include "cpmedia/camera/frame.h"

#include <QOpenGLFunctions>
#include <QOpenGLWidget>

#include <atomic>
#include <memory>
#include <mutex>
#include <vector>

class QOpenGLShaderProgram;

namespace cpmedia {
namespace camera {

class CameraSession;

// OpenGL preview widget for a CameraSession.
//
// The widget only renders frames; capture and orchestration stay in the core
// library. Frames arrive on the capture thread and are drawn on the GUI thread
// using a single shared GL context.
class CPMEDIA_CAMERA_API CameraGridView : public QOpenGLWidget, protected QOpenGLFunctions
{
    Q_OBJECT

public:
    explicit CameraGridView(QWidget *parent = nullptr);
    ~CameraGridView() override;

    // The session must outlive the widget, or be detached with setSession(nullptr)
    // before it is destroyed.
    void setSession(CameraSession *session);

    void setGrid(int columns, int rows);
    int columns() const { return m_columns; }
    int rows() const { return m_rows; }
    int channelCount() const { return m_columns * m_rows; }

    // Drops all pending frames and releases cached GL resources.
    void clear();

protected:
    void initializeGL() override;
    void paintGL() override;

private:
    struct ChannelGl;

    void onFrame(int channel, Frame frame);
    void scheduleUpdate();
    void syncChannels();
    void ensureCpuTextures(ChannelGl &channel, const Frame &frame);
    bool ensureExtTexture(ChannelGl &channel, const Frame &frame);
    void destroyChannelGl(ChannelGl &channel);
    void resetGlResources();

    CameraSession *m_session = nullptr;
    int m_columns = 4;
    int m_rows = 2;

    std::mutex m_mutex;
    std::vector<std::unique_ptr<ChannelGl>> m_channels;
    std::vector<Frame> m_pending;
    std::vector<Frame> m_last;

    QOpenGLShaderProgram *m_programCpu = nullptr;
    QOpenGLShaderProgram *m_programExt = nullptr;
    std::atomic_bool m_updateQueued{false};
    std::atomic_bool m_glReset{false};

    void *m_eglDisplay = nullptr;
    void *m_createImage = nullptr;
    void *m_destroyImage = nullptr;
    void *m_imageTargetTexture = nullptr;
};

} // namespace camera
} // namespace cpmedia

#endif // CPMEDIA_CAMERA_GRID_VIEW_H
