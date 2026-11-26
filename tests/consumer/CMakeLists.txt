cmake_minimum_required(VERSION 3.16)
project(cpmedia-camera-consumer LANGUAGES CXX)

# Build against an installed cpmedia-camera SDK:
#   cmake -S . -B build -DCMAKE_PREFIX_PATH=/path/to/prefix
find_package(CpMediaCamera 1.0 REQUIRED)

add_executable(consumer main.cpp)
target_link_libraries(consumer PRIVATE cpmedia::Core)
