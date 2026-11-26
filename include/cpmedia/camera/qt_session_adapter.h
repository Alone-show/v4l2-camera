#ifndef CPMEDIA_CAMERA_QT_SESSION_ADAPTER_H
#define CPMEDIA_CAMERA_QT_SESSION_ADAPTER_H

#include "cpmedia/camera/export.h"

#include <QObject>
#include <QString>

#include <atomic>
#include <mutex>

namespace cpmedia {
namespace camera {

class CameraSession;

// Bridges CameraSession callbacks (capture threads) to Qt signals delivered on
// the thread that owns the adapter.
class CPMEDIA_CAMERA_API QtSessionAdapter : public QObject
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
} // namespace cpmedia

#endif // CPMEDIA_CAMERA_QT_SESSION_ADAPTER_H
