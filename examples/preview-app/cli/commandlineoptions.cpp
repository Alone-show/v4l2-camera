#include "commandlineoptions.h"

#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QTextStream>

namespace {

const char *kAppDescription =
    "Qt / V4L2 camera preview rendered with OpenGL ES 2.0.\n"
    "Runs interactively by default, or as a headless self-test with --autostart.";

void printError(const QString &message)
{
    QTextStream(stderr) << message << "\n";
}

bool parseResolution(const QString &value, CommandLineOptions *options)
{
    if (value == QStringLiteral("720")) {
        options->width = 1280;
        options->height = 720;
        return true;
    }
    if (value == QStringLiteral("1080")) {
        options->width = 1920;
        options->height = 1080;
        return true;
    }
    printError(QStringLiteral("Invalid --resolution '%1' (expected 720 or 1080).").arg(value));
    return false;
}

bool parseFrames(const QString &value, CommandLineOptions *options)
{
    bool ok = false;
    const int frames = value.toInt(&ok);
    if (!ok || frames <= 0) {
        printError(QStringLiteral("Invalid --frames '%1' (expected a positive integer).").arg(value));
        return false;
    }
    options->frames = frames;
    return true;
}

} // namespace

bool parseCommandLine(int argc, char *argv[], CommandLineOptions *options)
{
    Q_UNUSED(argc)
    Q_UNUSED(argv)

    QCommandLineParser parser;
    parser.setApplicationDescription(QString::fromLatin1(kAppDescription));

    const QCommandLineOption deviceOption(
        QStringList() << QStringLiteral("device") << QStringLiteral("devices"),
        QStringLiteral("V4L2 capture node(s) to use. Repeat the option or separate nodes with "
                       "commas to override automatic detection."),
        QStringLiteral("paths"));
    const QCommandLineOption resolutionOption(
        QStringLiteral("resolution"),
        QStringLiteral("Sensor resolution: 720 or 1080."),
        QStringLiteral("mode"));
    const QCommandLineOption framesOption(
        QStringLiteral("frames"),
        QStringLiteral("Exit successfully once every channel has captured this many frames "
                       "(headless mode)."),
        QStringLiteral("count"));
    const QCommandLineOption autostartOption(QStringLiteral("autostart"),
                                             QStringLiteral("Start capture immediately without UI."));

    parser.addOption(deviceOption);
    parser.addOption(resolutionOption);
    parser.addOption(framesOption);
    parser.addOption(autostartOption);
    parser.addHelpOption();
    parser.addVersionOption();

    parser.process(*QCoreApplication::instance());

    if (parser.isSet(deviceOption)) {
        const QStringList raw = parser.values(deviceOption);
        for (const QString &value : raw) {
            const QStringList parts = value.split(QLatin1Char(','), Qt::SkipEmptyParts);
            for (const QString &part : parts) {
                const QString trimmed = part.trimmed();
                if (!trimmed.isEmpty()) {
                    options->devices << trimmed;
                }
            }
        }
    }
    if (parser.isSet(resolutionOption) && !parseResolution(parser.value(resolutionOption), options)) {
        return false;
    }
    if (parser.isSet(framesOption) && !parseFrames(parser.value(framesOption), options)) {
        return false;
    }
    options->autostart = parser.isSet(autostartOption);
    return true;
}
