#include "mainwindow.h"

#include "cpmedia/camera/camera_grid_view.h"
#include "cpmedia/camera/camera_session.h"
#include "cpmedia/camera/qt_session_adapter.h"
#include "cpmedia/camera/types.h"

#include <QButtonGroup>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

using cpmedia::camera::CameraGridView;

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
    , m_session(new cpmedia::camera::CameraSession())
    , m_adapter(new cpmedia::camera::QtSessionAdapter(m_session.get()))
{
    m_grid->setGrid(kColumns, kRows);
    m_channelDevices.resize(kChannelCount);

    cpmedia::camera::CameraSession::Config config;
    config.channelCount = kChannelCount;
    config.width = m_previewWidth;
    config.height = m_previewHeight;
    m_session->setConfig(config);
    m_grid->setSession(m_session.get());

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

    connect(m_adapter.get(), &cpmedia::camera::QtSessionAdapter::channelStateChanged, this,
            [this](int index, int state, const QString &message) {
                if (static_cast<cpmedia::camera::ChannelState>(state)
                    != cpmedia::camera::ChannelState::Error) {
                    return;
                }
                if (index < 0) {
                    m_status->setText(message.isEmpty() ? tr("Camera error") : message);
                } else {
                    m_status->setText(QStringLiteral("CH%1: %2").arg(index + 1).arg(message));
                }
            });

    connect(m_captionTimer, &QTimer::timeout, this, &MainWindow::refreshCaptions);
    m_captionTimer->start(kCaptionRefreshMs);

    setWindowTitle(tr("CPMedia Camera Preview (V4L2 8-Channel)"));
    resize(1600, 900);
    updateControls();
}

MainWindow::~MainWindow()
{
    m_grid->setSession(nullptr);
    if (m_session) {
        m_session->stop();
    }
    m_adapter.reset();
    m_session.reset();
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

void MainWindow::populateDevices()
{
    m_session->refreshDevices();

    const int channels = channelCount();
    for (int i = 0; i < channels; ++i) {
        m_channelDevices[i] = toQString(m_session->channelDevice(i));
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
    // No GL rendering happens in headless mode: detach the preview widget so
    // the capture thread can recycle buffers immediately.
    m_grid->setSession(nullptr);

    cpmedia::camera::CameraSession::Config config = m_session->config();
    config.deviceOverride.clear();
    for (const QString &device : devices) {
        config.deviceOverride.push_back(device.toStdString());
    }
    config.width = width;
    config.height = height;
    m_session->setConfig(config);

    m_previewWidth = width;
    m_previewHeight = height;

    populateDevices();
    restartAll(width, height);
}

void MainWindow::stopPreview()
{
    m_session->stop();
    m_grid->clear();
    updateControls();
    m_status->setText(tr("Stopped"));
}

int MainWindow::channelCount() const
{
    return kChannelCount;
}

int MainWindow::assignedChannelCount() const
{
    return m_session->assignedChannelCount();
}

bool MainWindow::isPreviewRunning() const
{
    const int assigned = m_session->assignedChannelCount();
    if (assigned == 0) {
        return false;
    }

    for (int i = 0; i < channelCount(); ++i) {
        if (m_channelDevices.at(i).isEmpty()) {
            continue;
        }
        if (m_session->stats(i).state != cpmedia::camera::ChannelState::Streaming) {
            return false;
        }
    }
    return true;
}

int MainWindow::framesCaptured() const
{
    int total = 0;
    for (int i = 0; i < channelCount(); ++i) {
        if (!m_channelDevices.at(i).isEmpty()) {
            total += m_session->stats(i).frames;
        }
    }
    return total;
}

int MainWindow::minFramesCaptured() const
{
    return m_session->minFramesCaptured();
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
    return m_channelDevices.value(index);
}

int MainWindow::channelFrames(int index) const
{
    return m_session->stats(index).frames;
}

void MainWindow::setResolution(int width, int height)
{
    if (width == m_previewWidth && height == m_previewHeight) {
        return;
    }
    m_previewWidth = width;
    m_previewHeight = height;
    m_grid->clear();

    if (m_session->isRunning()) {
        const bool restarted = m_session->setResolution(width, height);
        updateControls();
        refreshCaptions();
        int startedChannels = 0;
        for (int i = 0; i < channelCount(); ++i) {
            if (m_session->stats(i).state == cpmedia::camera::ChannelState::Streaming) {
                ++startedChannels;
            }
        }
        m_status->setText(restarted
                              ? tr("Streaming %1 / %2 (%3 x %4, NV12)")
                                    .arg(startedChannels)
                                    .arg(m_session->assignedChannelCount())
                                    .arg(width)
                                    .arg(height)
                              : tr("Failed to switch resolution"));
    }
}

void MainWindow::restartAll(int width, int height)
{
    stopPreview();

    m_previewWidth = width;
    m_previewHeight = height;

    cpmedia::camera::CameraSession::Config config = m_session->config();
    config.width = width;
    config.height = height;
    m_session->setConfig(config);

    const bool started = m_session->start();
    updateControls();
    refreshCaptions();

    if (!started) {
        if (m_status->text().isEmpty() || m_status->text() == tr("Stopped")) {
            m_status->setText(tr("Failed to start capture"));
        }
        return;
    }

    int startedChannels = 0;
    for (int i = 0; i < channelCount(); ++i) {
        if (m_session->stats(i).state == cpmedia::camera::ChannelState::Streaming) {
            ++startedChannels;
        }
    }
    m_status->setText(tr("Streaming %1 / %2 (%3 x %4, NV12)")
                          .arg(startedChannels)
                          .arg(m_session->assignedChannelCount())
                          .arg(width)
                          .arg(height));
}

void MainWindow::refreshCaptions()
{
    for (int i = 0; i < m_captions.size(); ++i) {
        const QString device = m_channelDevices.at(i);
        QString text = QStringLiteral("CH%1").arg(i + 1);
        if (device.isEmpty()) {
            text += QStringLiteral("   (no signal)");
        } else {
            text += QStringLiteral("   %1   frames=%2").arg(device).arg(m_session->stats(i).frames);
        }
        m_captions[i]->setText(text);
    }
}

void MainWindow::updateControls()
{
    const int assigned = m_session->assignedChannelCount();
    const bool running = m_session->isRunning();
    m_startButton->setEnabled(assigned > 0 && !running);
    m_stopButton->setEnabled(running);
}
