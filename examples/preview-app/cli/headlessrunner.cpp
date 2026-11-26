#include "headlessrunner.h"

#include "mainwindow.h"

#include <QTimer>

#include <cstdio>

namespace {

constexpr int kPollIntervalMs = 100;
constexpr int kMaxTicks = 150; // 15 s
constexpr int kExitSuccess = 0;
constexpr int kExitTimeout = 2;

} // namespace

HeadlessRunner::HeadlessRunner(MainWindow *window, const CommandLineOptions &options,
                               QObject *parent)
    : QObject(parent)
    , m_window(window)
    , m_options(options)
    , m_timer(new QTimer(this))
    , m_ticks(0)
{
    m_timer->setInterval(kPollIntervalMs);
    connect(m_timer, &QTimer::timeout, this, &HeadlessRunner::poll);
}

void HeadlessRunner::start()
{
    m_window->startHeadless(m_options.devices, m_options.width, m_options.height);
    reportStart();
    m_timer->start();
}

void HeadlessRunner::poll()
{
    ++m_ticks;

    if (m_window->minFramesCaptured() >= m_options.frames) {
        m_timer->stop();
        reportSuccess();
        emit finished(kExitSuccess);
        return;
    }

    if (m_ticks >= kMaxTicks) {
        m_timer->stop();
        reportTimeout();
        emit finished(kExitTimeout);
    }
}

void HeadlessRunner::reportStart()
{
    std::printf("TEST_START n=%d %dx%d running=%d\n", m_window->assignedChannelCount(),
                m_options.width, m_options.height, m_window->isPreviewRunning() ? 1 : 0);
    std::fflush(stdout);
}

void HeadlessRunner::reportSuccess()
{
    for (int i = 0; i < m_window->channelCount(); ++i) {
        const QString device = m_window->channelDevice(i);
        if (device.isEmpty()) {
            continue;
        }
        std::printf("TEST_OK ch=%d dev=%s frames=%d\n", i, qPrintable(device),
                    m_window->channelFrames(i));
    }
    const int width = m_window->activeWidth();
    const int height = m_window->activeHeight();
    std::printf("TEST_OK channels=%d frames_each=%d res=%dx%d size=%d\n",
                m_window->assignedChannelCount(), m_window->minFramesCaptured(), width, height,
                width * height * 3 / 2);
    std::fflush(stdout);
}

void HeadlessRunner::reportTimeout()
{
    for (int i = 0; i < m_window->channelCount(); ++i) {
        const QString device = m_window->channelDevice(i);
        if (device.isEmpty()) {
            continue;
        }
        std::printf("TEST_TIMEOUT ch=%d dev=%s frames=%d\n", i, qPrintable(device),
                    m_window->channelFrames(i));
    }
    std::fprintf(stderr, "TEST_TIMEOUT\n");
    std::fflush(stdout);
}
