#ifndef V4L_CAM_GRID_VIEW_H
#define V4L_CAM_GRID_VIEW_H

#include "v4l/camera/export.h"
#include "v4l/camera/frame.h"

#include <QOpenGLFunctions>
#include <QOpenGLWidget>

#include <atomic>
#include <memory>
#include <mutex>
#include <vector>

class QOpenGLShaderProgram;

namespace v4l {
namespace camera {

// OpenGL preview widget for frames supplied by the application.
//
// The widget only renders frames; capture and orchestration stay in the core
// library. Frames arrive on the capture thread and are drawn on the GUI thread
// using a single shared GL context.
class V4L_CAM_API CameraGridView : public QOpenGLWidget, protected QOpenGLFunctions
{
    Q_OBJECT

public:
    explicit CameraGridView(QWidget *parent = nullptr);
    ~CameraGridView() override;

    // Thread-safe. The caller must stop submitting before destroying the widget.
    // The cell number is independent of the capture device index.
    void submitFrame(int cell, Frame frame);

    void setGrid(int columns, int rows);
    int columns() const { return m_columns; }
    int rows() const { return m_rows; }
    int channelCount() const { return m_columns * m_rows; }

    // GUI thread only. Stop submitting frames before clearing the widget to
    // release zero-copy buffers ahead of stopping their capture sources.
    void clear();

protected:
    void initializeGL() override;
    void paintGL() override;

private:
    struct ChannelGl;

    void scheduleUpdate();
    void syncChannels();
    void ensureCpuTextures(ChannelGl &channel, const Frame &frame);
    bool ensureExtTexture(ChannelGl &channel, const Frame &frame);
    void destroyChannelGl(ChannelGl &channel);
    void resetGlResources();

    int m_columns = 4;
    int m_rows = 2;

    std::mutex m_mutex;
    std::vector<std::unique_ptr<ChannelGl>> m_channels;
    std::vector<Frame> m_pending;
    std::vector<Frame> m_last;

    QOpenGLShaderProgram *m_programCpu = nullptr;
    QOpenGLShaderProgram *m_programExt = nullptr;
    std::atomic_bool m_updateQueued{false};

    void *m_eglDisplay = nullptr;
    void *m_createImage = nullptr;
    void *m_destroyImage = nullptr;
    void *m_imageTargetTexture = nullptr;
};

} // namespace camera
} // namespace v4l

#endif // V4L_CAM_GRID_VIEW_H
