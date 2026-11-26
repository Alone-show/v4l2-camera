#ifndef HEADLESSRUNNER_H
#define HEADLESSRUNNER_H

#include "commandlineoptions.h"

#include <QObject>

class MainWindow;
class QTimer;

class HeadlessRunner : public QObject
{
    Q_OBJECT

public:
    explicit HeadlessRunner(MainWindow *window, const CommandLineOptions &options,
                            QObject *parent = nullptr);

    void start();

signals:
    void finished(int exitCode);

private slots:
    void poll();

private:
    void reportStart();
    void reportSuccess();
    void reportTimeout();

    MainWindow *m_window;
    CommandLineOptions m_options;
    QTimer *m_timer;
    int m_ticks;
};

#endif // HEADLESSRUNNER_H
