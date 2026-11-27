cmake_minimum_required(VERSION 3.16)
project(v4l-cam-consumer LANGUAGES CXX)

# Build against an installed v4l-cam SDK:
#   cmake -S . -B build -DCMAKE_PREFIX_PATH=/path/to/prefix
find_package(V4lCam 2.0 REQUIRED)

add_executable(consumer main.cpp)
target_link_libraries(consumer PRIVATE v4l::Core)
