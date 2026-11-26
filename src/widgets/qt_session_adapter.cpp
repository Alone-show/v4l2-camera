#include "cpmedia/camera/qt_session_adapter.h"

#include "cpmedia/camera/camera_session.h"

#include <QMetaObject>
#include <QPointer>

namespace cpmedia {
namespace camera {

QtSessionAdapter::QtSessionAdapter(CameraSession *session, QObject *parent)
    : QObject(parent)
    , m_session(session)
{
    if (m_session == nullptr) {
        return;
    }

    m_session->setStateCallback([this](int channel, ChannelState state, const Error &error) {
        if (!m_alive.load()) {
            return;
        }
        std::lock_guard<std::mutex> lock(m_callbackMutex);
        if (!m_alive.load()) {
            return;
        }

        const QString message = QString::fromStdString(error.message);
        const int stateValue = static_cast<int>(state);
        QPointer<QtSessionAdapter> guard(this);
        QMetaObject::invokeMethod(this, [guard, channel, stateValue, message] {
            if (guard && guard->m_alive.load()) {
                emit guard->channelStateChanged(channel, stateValue, message);
            }
        }, Qt::QueuedConnection);
    });
}

QtSessionAdapter::~QtSessionAdapter()
{
    {
        std::lock_guard<std::mutex> lock(m_callbackMutex);
        m_alive.store(false);
    }
    if (m_session != nullptr) {
        m_session->setStateCallback(nullptr);
    }
}

} // namespace camera
} // namespace cpmedia
