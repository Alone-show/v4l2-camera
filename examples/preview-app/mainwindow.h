#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QEvent>
#include <QMainWindow>
#include <QString>
#include <QStringList>
#include <QVector>

#include <memory>

namespace cpmedia {
namespace camera {
class CameraSession;
class CameraGridView;
class QtSessionAdapter;
} // namespace camera
} // namespace cpmedia

class QButtonGroup;
class QLabel;
class QPushButton;
class QTimer;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    void startHeadless(const QStringList &devices, int width, int height);
    bool isPreviewRunning() const;
    int framesCaptured() const;
    int minFramesCaptured() const;
    int activeWidth() const;
    int activeHeight() const;
    int assignedChannelCount() const;
    int channelCount() const;
    QString channelDevice(int index) const;
    int channelFrames(int index) const;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void buildLayout();
    void populateDevices();
    void startPreview();
    void stopPreview();
    void setResolution(int width, int height);
    void restartAll(int width, int height);
    void layoutCaptions();
    void refreshCaptions();
    void updateControls();

    cpmedia::camera::CameraGridView *m_grid;
    QVector<QLabel *> m_captions;
    QVector<QString> m_channelDevices;

    QLabel *m_status;
    QPushButton *m_startButton;
    QPushButton *m_stopButton;
    QPushButton *m_btn720p;
    QPushButton *m_btn1080p;
    QButtonGroup *m_resGroup;
    QTimer *m_captionTimer;

    std::unique_ptr<cpmedia::camera::CameraSession> m_session;
    std::unique_ptr<cpmedia::camera::QtSessionAdapter> m_adapter;

    int m_previewWidth = 1280;
    int m_previewHeight = 720;
};

#endif // MAINWINDOW_H
