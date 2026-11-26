# CPMedia Camera SDK 集成指南

本文说明如何使用安装后的 SDK 目录：

```
<prefix>/include/cpmedia/camera/*.h
<prefix>/lib/libcpmedia-camera-core.so
<prefix>/lib/libcpmedia-camera-widgets.so
<prefix>/lib/cmake/CpMediaCamera/*
<prefix>/lib/pkgconfig/cpmedia-camera-*.pc
<prefix>/lib/cpmedia-camera.pri
```

安装时显式指定 prefix，确保生成的 `.pc` / `.pri` 中路径正确：

```sh
cmake -S . -B build -DCMAKE_INSTALL_PREFIX=/opt/cpmedia-camera
cmake --build build -j"$(nproc)"
cmake --install build
```

## CMake（仅 core，无 Qt）

```cmake
find_package(CpMediaCamera 1.0 REQUIRED)

add_executable(my_tool main.cpp)
target_link_libraries(my_tool PRIVATE cpmedia::Core)
```

配置时指定 `-DCMAKE_PREFIX_PATH=/opt/cpmedia-camera`。导出的 target 会自动传递
头文件目录、C++17 和 pthread 依赖。

## CMake（使用 Qt 预览控件）

```cmake
find_package(CpMediaCamera 1.0 REQUIRED)
find_package(Qt5 REQUIRED COMPONENTS Core Gui Widgets)

add_executable(my_app main.cpp)
target_link_libraries(my_app PRIVATE cpmedia::Widgets Qt5::Widgets)
```

`cpmedia::Widgets` 已经链接 Qt5 Widgets/OpenGL；再次链接 `Qt5::Widgets` 不会有副作用，
同时让使用方可以直接包含 Qt 头文件。

### Qt 没有 CMake 包文件时

如果目标 rootfs 只有 qmake 形式的 Qt 5（很多厂商 sysroot 都是这样），
`find_package(Qt5)` 会失败。SDK 提供了
`<prefix>/lib/cmake/CpMediaCamera/FindCpMediaQt5.cmake`，
`CpMediaCameraConfig.cmake` 会自动把它作为兜底；也可以直接引用：

```cmake
list(APPEND CMAKE_MODULE_PATH "/opt/cpmedia-camera/lib/cmake/CpMediaCamera")
include(FindCpMediaQt5)
cpmedia_find_qt5_via_qmake()
```

当 qmake 不在 `PATH` 中时设置 `CPMEDIA_QMAKE_HINT`，例如交叉编译：

```sh
cmake -S . -B build-aarch64 \
    -DCMAKE_TOOLCHAIN_FILE=/path/to/cpmedia-camera/cmake/toolchains/cpdevice-aarch64.cmake
```

## pkg-config

```sh
pkg-config --cflags --libs cpmedia-camera-core
```

```make
CFLAGS  += $(shell pkg-config --cflags cpmedia-camera-core)
LDLIBS  += $(shell pkg-config --libs cpmedia-camera-core)
```

widgets 的 `.pc` 文件带有 core 依赖；Qt 相关编译/链接参数需要由使用方自行补充
（在 Qt5Widgets / Qt5OpenGL 的 `.pc` 存在时，可使用
`pkg-config --cflags --libs Qt5Widgets Qt5OpenGL`）。

## qmake

```pro
QT += core gui widgets opengl   # 只有使用预览控件时才需要
CONFIG += c++17

include(/opt/cpmedia-camera/lib/cpmedia-camera.pri)
CONFIG += cpmedia_camera_widgets   # 可选：链接预览控件
```

`.pri` 会添加头文件目录、`-L<prefix>/lib`、`-lcpmedia-camera-core`；
启用 `cpmedia_camera_widgets` 时额外添加
`-lcpmedia-camera-widgets -lEGL -lGLESv2`。

## 交叉编译使用方

可以直接使用 SDK 的工具链文件，或在自己的工具链中设置相同变量：

```cmake
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR aarch64)
set(CMAKE_C_COMPILER   /path/to/aarch64-none-linux-gnu-gcc)
set(CMAKE_CXX_COMPILER /path/to/aarch64-none-linux-gnu-g++)
set(CMAKE_SYSROOT      /path/to/sysroot)
set(CPMEDIA_QMAKE_HINT /path/to/sysroot/usr/lib/qt5/bin/qmake)
```

`CMAKE_PREFIX_PATH` 应指向针对同一 sysroot 构建/安装的 SDK。
core 不依赖 Qt，因此无界面使用方只需要交叉编译器和 SDK 本身。

## 线程契约（回顾）

| 调用 | 线程 |
| --- | --- |
| `start`、`stop`、`setResolution`、`setConfig`、`refreshDevices` | 任一单一线程，内部串行化；禁止在回调中调用 |
| `FrameCallback` | 各通道的采集线程 |
| `StateCallback` | 采集线程，或调用 `start` / `stop` 的线程 |
| `CameraGridView` 绘制 / `QtSessionAdapter` 信号 | Qt GUI 线程 |

`Frame` 句柄线程安全且带引用计数；最后一个句柄释放时 buffer 归还驱动。
`CameraSession` 只暴露一个 frame callback 和一个 state callback；预览控件占用
frame callback 槽位，因此在接入其他消费者前必须调用 `setSession(nullptr)` 解绑。

## 旧 API 映射

| 旧符号（SDK 化之前） | 新符号 |
| --- | --- |
| `V4l2DeviceInfo` | `cpmedia::camera::DeviceInfo` |
| `V4l2DeviceMonitor::discover()` | `DeviceEnumerator::enumerate()` / `CameraSession::devices()` |
| `SensorFormatConfigurer::resolutionCommand()` | `SensorConfigurator::buildCommand()` |
| `SensorFormatConfigurer::execute()` | `SensorConfigurator::execute()` |
| `V4l2Capture` | `VideoSource` |
| `V4l2Capture::DmabufFrame` | `Frame`（零拷贝：`dmaBufFd()`） |
| `CameraGridView` + `MainWindow` 编排 | `CameraSession` |
| `MainWindow` | `examples/preview-app`（仅示例壳） |
