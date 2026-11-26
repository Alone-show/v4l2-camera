TEMPLATE = app
CONFIG += console c++17
CONFIG -= app_bundle
TARGET = consumer-qmake
SOURCES += main.cpp

# Installed by the SDK at build time; points at the configured prefix.
include($$V4L_CAM_INSTALL/lib/v4l-cam.pri)
