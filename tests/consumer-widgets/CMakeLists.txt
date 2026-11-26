cmake_minimum_required(VERSION 3.16)
project(cpmedia-camera-widgets-consumer LANGUAGES CXX)

find_package(CpMediaCamera 1.0 REQUIRED)
find_package(Qt5 REQUIRED COMPONENTS Core Gui Widgets)

add_executable(consumer-widgets main.cpp)
target_link_libraries(consumer-widgets PRIVATE cpmedia::Widgets Qt5::Widgets)
