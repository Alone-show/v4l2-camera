TEMPLATE = app
CONFIG += console c++17
CONFIG -= app_bundle
TARGET = consumer-qmake
SOURCES += main.cpp

# Installed by the SDK at build time; points at the configured prefix.
include($$CPMEDIA_INSTALL/lib/cpmedia-camera.pri)
