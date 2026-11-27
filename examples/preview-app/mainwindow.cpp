#include "mainwindow.h"

#include "v4l/camera/camera_grid_view.h"
#include "v4l/camera/camera_manager.h"
#include "v4l/camera/sensor_configurator.h"

#include <QButtonGroup>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>
#include <limits>
#include <utility>

using v4l::camera::CameraGridView;
using v4l::camera::CameraManager;

namespace {

constexpr int kChannelCount = 8;
constexpr int kColumns = 4;
constexpr int kRows = 2;

constexpr int kWidth720 = 1280;
constexpr int kHeight720 = 720;
constexpr int kWidth1080 = 1920;
constexpr int kHeight1080 = 1080;

constexpr int kCaptionRefreshMs = 500;
constexpr int kCaptionHeight = 18;

QString toQString(const std::string &value)
{
    return QString::fromStdString(value);
}

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , m_grid(new CameraGridView(this))
    , m_status(new QLabel(tr("Stopped"), this))
    , m_startButton(new QPushButton(tr("Start"), this))
    , m_stopButton(new QPushButton(tr("Stop"), this))
    , m_btn720p(new QPushButton(tr("720p"), this))
    , m_btn1080p(new QPushButton(tr("1080p"), this))
    , m_resGroup(new QButtonGroup(this))
    , m_captionTimer(new QTimer(this))
{
    m_grid->setGrid(kColumns, kRows);

    m_btn720p->setCheckable(true);
    m_btn1080p->setCheckable(true);
    m_btn720p->setChecked(true);
    m_resGroup->setExclusive(true);
    m_resGroup->addButton(m_btn720p);
    m_resGroup->addButton(m_btn1080p);

    buildLayout();
    populateDevices();

    connect(m_startButton, &QPushButton::clicked, this, [this] { startPreview(); });
    connect(m_stopButton, &QPushButton::clicked, this, [this] { stopPreview(); });
    connect(m_btn720p, &QPushButton::clicked, this, [this] { setResolution(kWidth720, kHeight720); });
    connect(m_btn1080p, &QPushButton::clicked, this, [this] { setResolution(kWidth1080, kHeight1080); });

    connect(m_captionTimer, &QTimer::timeout, this, &MainWindow::refreshCaptions);
    m_captionTimer->start(kCaptionRefreshMs);

    setWindowTitle(tr("V4lCam Camera Preview (V4L2 8-Channel)"));
    resize(1600, 900);
    updateControls();
}

MainWindow::~MainWindow()
{
    stopPreview();
}

void MainWindow::buildLayout()
{
    auto *centralWidget = new QWidget(this);
    auto *root = new QVBoxLayout(centralWidget);

    m_grid->installEventFilter(this);

    for (int i = 0; i < kChannelCount; ++i) {
        auto *caption = new QLabel(m_grid);
        caption->setStyleSheet(QStringLiteral(
            "background:rgba(20,20,20,150);color:#e6e6e6;padding:0px 4px;font-family:monospace;"));
        caption->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        caption->raise();
        m_captions << caption;
    }

    auto *controls = new QHBoxLayout;
    controls->addWidget(m_btn720p);
    controls->addWidget(m_btn1080p);
    controls->addWidget(m_startButton);
    controls->addWidget(m_stopButton);
    controls->addStretch();
    controls->addWidget(m_status);

    root->addWidget(m_grid, 1);
    root->addLayout(controls);
    setCentralWidget(centralWidget);
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_grid && event->type() == QEvent::Resize) {
        layoutCaptions();
    }
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::layoutCaptions()
{
    const int tileWidth = m_grid->width() / m_grid->columns();
    const int tileHeight = m_grid->height() / m_grid->rows();
    for (int i = 0; i < m_captions.size(); ++i) {
        const int column = i % m_grid->columns();
        const int row = i / m_grid->columns();
        m_captions[i]->setGeometry(column * tileWidth, row * tileHeight, tileWidth, kCaptionHeight);
        m_captions[i]->raise();
    }
}

void MainWindow::populateDevices(const QStringList &paths)
{
    std::vector<std::string> explicitPaths;
    for (const QString &path : paths) {
        explicitPaths.push_back(path.toStdString());
    }
    const auto devices = CameraManager::devices(explicitPaths);
    const int count = static_cast<int>(std::min(devices.size(), std::size_t{kChannelCount}));
    m_cameras.clear();
    for (int cell = 0; cell < count; ++cell) {
        auto camera = std::make_unique<CameraManager>(cell, devices);
        if (!m_headless) {
            camera->setFrameCallback([this, cell](v4l::camera::Frame frame) {
                std::lock_guard<std::mutex> lock(m_frameDeliveryMutex);
                if (m_deliverFrames) {
                    m_grid->submitFrame(cell, std::move(frame));
                }
            });
        }
        camera->setErrorCallback([this, cell](const v4l::camera::Error &error) {
            const QString message = toQString(error.message);
            QMetaObject::invokeMethod(this, [this, cell, message] {
                if (cell < assignedChannelCount()
                    && m_cameras[cell]->stats().state == v4l::camera::ChannelState::Error) {
                    m_status->setText(QStringLiteral("CH%1: %2").arg(cell + 1).arg(message));
                }
            }, Qt::QueuedConnection);
        });
        m_cameras.push_back(std::move(camera));
    }

    refreshCaptions();

    if (assignedChannelCount() == 0) {
        m_status->setText(tr("No capture devices found"));
    }
}

void MainWindow::startPreview()
{
    restartAll(m_previewWidth, m_previewHeight);
}

void MainWindow::startHeadless(const QStringList &devices, int width, int height)
{
    stopPreview();
    m_headless = true;
    populateDevices(devices);
    restartAll(width, height);
}

void MainWindow::stopPreview()
{
    {
        std::lock_guard<std::mutex> lock(m_frameDeliveryMutex);
        m_deliverFrames = false;
    }
    m_grid->clear();
    for (const auto &camera : m_cameras) {
        camera->stop();
    }
    updateControls();
    m_status->setText(tr("Stopped"));
}

int MainWindow::channelCount() const
{
    return kChannelCount;
}

int MainWindow::assignedChannelCount() const
{
    return static_cast<int>(m_cameras.size());
}

bool MainWindow::isPreviewRunning() const
{
    return !m_cameras.empty()
        && std::all_of(m_cameras.begin(), m_cameras.end(),
                       [](const auto &camera) { return camera->isRunning(); });
}

bool MainWindow::anyCameraRunning() const
{
    return std::any_of(m_cameras.begin(), m_cameras.end(),
                       [](const auto &camera) { return camera->isRunning(); });
}

int MainWindow::framesCaptured() const
{
    int total = 0;
    for (const auto &camera : m_cameras) {
        total += camera->stats().frames;
    }
    return total;
}

int MainWindow::minFramesCaptured() const
{
    if (m_cameras.empty()) {
        return 0;
    }
    int frames = std::numeric_limits<int>::max();
    for (const auto &camera : m_cameras) {
        frames = std::min(frames, camera->stats().frames);
    }
    return frames;
}

int MainWindow::activeWidth() const
{
    return m_previewWidth;
}

int MainWindow::activeHeight() const
{
    return m_previewHeight;
}

QString MainWindow::channelDevice(int index) const
{
    return index >= 0 && index < assignedChannelCount()
        ? toQString(m_cameras[index]->device().videoNode) : QString{};
}

int MainWindow::channelFrames(int index) const
{
    return index >= 0 && index < assignedChannelCount() ? m_cameras[index]->stats().frames : 0;
}

void MainWindow::setResolution(int width, int height)
{
    if (width == m_previewWidth && height == m_previewHeight) {
        return;
    }
    m_previewWidth = width;
    m_previewHeight = height;
    if (anyCameraRunning()) {
        restartAll(width, height);
    }
}

void MainWindow::restartAll(int width, int height)
{
    stopPreview();

    m_previewWidth = width;
    m_previewHeight = height;

    std::vector<v4l::camera::DeviceInfo> devices;
    for (const auto &camera : m_cameras) {
        devices.push_back(camera->device());
    }
    // Configure all pads before any output of a shared decoder starts.
    v4l::camera::Error setupError;
    if (!v4l::camera::SensorConfigurator::apply(devices, width, height, &setupError)) {
        m_status->setText(toQString(setupError.message));
        return;
    }

    {
        std::lock_guard<std::mutex> lock(m_frameDeliveryMutex);
        m_deliverFrames = !m_headless;
    }
    CameraManager::Config config;
    config.capture.width = width;
    config.capture.height = height;
    config.configureSensorFormat = false;
    int startedChannels = 0;
    for (const auto &camera : m_cameras) {
        if (camera->start(config)) {
            ++startedChannels;
        }
    }
    updateControls();
    refreshCaptions();

    if (startedChannels == 0) {
        m_status->setText(tr("Failed to start capture"));
        return;
    }

    m_status->setText(tr("Streaming %1 / %2 (%3 x %4, NV12)")
                          .arg(startedChannels)
                          .arg(assignedChannelCount())
                          .arg(width)
                          .arg(height));
}

void MainWindow::refreshCaptions()
{
    for (int i = 0; i < m_captions.size(); ++i) {
        const QString device = channelDevice(i);
        QString text = QStringLiteral("CH%1").arg(i + 1);
        if (device.isEmpty()) {
            text += QStringLiteral("   (no signal)");
        } else {
            text += QStringLiteral("   %1   frames=%2").arg(device).arg(channelFrames(i));
        }
        m_captions[i]->setText(text);
    }
}

void MainWindow::updateControls()
{
    const bool running = anyCameraRunning();
    m_startButton->setEnabled(assignedChannelCount() > 0 && !running);
    m_stopButton->setEnabled(running);
}
