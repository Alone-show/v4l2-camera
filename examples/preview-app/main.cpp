#include "cli/commandlineoptions.h"
#include "cli/headlessrunner.h"
#include "mainwindow.h"

#include <QApplication>
#include <QCoreApplication>

int main(int argc, char *argv[])
{
    QApplication application(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("CPMediaCameraPreview"));
    QCoreApplication::setApplicationVersion(QStringLiteral("2.0.0"));

    CommandLineOptions options;
    if (!parseCommandLine(argc, argv, &options)) {
        return 1;
    }

    MainWindow window;

    // The runner must outlive the event loop below: declaring it inside the
    // branch would destroy its timer before exec() ever runs.
    HeadlessRunner runner(&window, options);
    if (options.autostart) {
        QObject::connect(&runner, &HeadlessRunner::finished, &application, &QCoreApplication::exit);
        runner.start();
    } else {
        window.show();
    }

    return application.exec();
}
