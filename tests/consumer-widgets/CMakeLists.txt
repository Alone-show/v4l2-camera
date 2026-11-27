cmake_minimum_required(VERSION 3.16)
project(v4l-cam-widgets-consumer LANGUAGES CXX)

find_package(V4lCam 2.0 REQUIRED)
find_package(Qt5 REQUIRED COMPONENTS Core Gui Widgets)

add_executable(consumer-widgets main.cpp)
target_link_libraries(consumer-widgets PRIVATE v4l::Widgets Qt5::Widgets)
