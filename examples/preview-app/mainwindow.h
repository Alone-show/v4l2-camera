#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QEvent>
#include <QMainWindow>
#include <QString>
#include <QStringList>
#include <QVector>

#include <memory>
#include <mutex>
#include <vector>

namespace v4l {
namespace camera {
class CameraManager;
class CameraGridView;
} // namespace camera
} // namespace v4l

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
    void populateDevices(const QStringList &paths = {});
    bool anyCameraRunning() const;
    void startPreview();
    void stopPreview();
    void setResolution(int width, int height);
    void restartAll(int width, int height);
    void layoutCaptions();
    void refreshCaptions();
    void updateControls();

    v4l::camera::CameraGridView *m_grid;
    QVector<QLabel *> m_captions;

    QLabel *m_status;
    QPushButton *m_startButton;
    QPushButton *m_stopButton;
    QPushButton *m_btn720p;
    QPushButton *m_btn1080p;
    QButtonGroup *m_resGroup;
    QTimer *m_captionTimer;

    std::vector<std::unique_ptr<v4l::camera::CameraManager>> m_cameras;
    std::mutex m_frameDeliveryMutex;
    bool m_deliverFrames = false;
    bool m_headless = false;

    int m_previewWidth = 1280;
    int m_previewHeight = 720;
};

#endif // MAINWINDOW_H
