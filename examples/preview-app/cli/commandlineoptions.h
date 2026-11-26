#ifndef COMMANDLINEOPTIONS_H
#define COMMANDLINEOPTIONS_H

#include <QString>
#include <QStringList>

struct CommandLineOptions {
    QStringList devices; // optional override; empty means auto-detect
    int width = 1280;
    int height = 720;
    bool autostart = false;
    int frames = 30;
};

bool parseCommandLine(int argc, char *argv[], CommandLineOptions *options);

#endif // COMMANDLINEOPTIONS_H
