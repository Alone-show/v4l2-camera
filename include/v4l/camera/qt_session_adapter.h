#ifndef V4L_CAM_QT_SESSION_ADAPTER_H
#define V4L_CAM_QT_SESSION_ADAPTER_H

#include "v4l/camera/export.h"

#include <QObject>
#include <QString>

#include <atomic>
#include <mutex>

namespace v4l {
namespace camera {

class CameraSession;

// Bridges CameraSession callbacks (capture threads) to Qt signals delivered on
// the thread that owns the adapter.
class V4L_CAM_API QtSessionAdapter : public QObject
{
    Q_OBJECT

public:
    explicit QtSessionAdapter(CameraSession *session, QObject *parent = nullptr);
    ~QtSessionAdapter() override;

signals:
    // `channel` is -1 for session-level errors.
    void channelStateChanged(int channel, int state, const QString &message);

private:
    CameraSession *m_session = nullptr;
    std::atomic_bool m_alive{true};
    std::mutex m_callbackMutex;
};

} // namespace camera
} // namespace v4l

#endif // V4L_CAM_QT_SESSION_ADAPTER_H
