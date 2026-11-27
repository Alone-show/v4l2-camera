# v4l-cam SDK 开发者文档

- SDK 版本：2.0.0
- 适用平台：Linux V4L2（aarch64 / x86_64）
- 语言标准：C++17
- 文档范围：公共 API、使用方法、集成方式、线程模型、故障排查
- 逐接口速查：[API_REFERENCE.md](API_REFERENCE.md)

---

## 1. 概述

v4l-cam SDK 提供多通道 V4L2 相机采集能力：

- 自动发现 `/dev/video*` 采集节点，并通过 media controller 拓扑解析上游 sensor。
- 通过 `media-ctl` 配置 sensor 的 mbus 格式，支持多通道共享同一 sensor 时按 pad 去重。
- `CameraManager(index)` 按索引管理单路设备；需要多路时由调用方持有多个实例。
- NV12 采集，支持 dma-buf 零拷贝（EGLImage / `GL_TEXTURE_EXTERNAL_OES`）和 CPU 拷贝兜底。
- 可选的 Qt 预览控件（`CameraGridView`），负责 4×2 或自定义网格渲染。
- 公共 API 不抛异常，错误通过返回值和回调传递。

### 1.1 模块划分

| 模块 | 库 | Qt 依赖 | 用途 |
| --- | --- | --- | --- |
| Core | `libv4l-cam-core.so` | 无 | 设备发现、sensor 配置、抓流、Session |
| Widgets | `libv4l-cam-widgets.so` | Qt5 Widgets/OpenGL | 预览控件、Qt 线程适配 |

### 1.2 不包含的能力

- Android Camera2 后端；部分 Rockchip Android 板卡可以使用同一套 V4L2 core。
- 录像、编码、推流。
- 稳定的 C ABI / JNI 接口。
- 自动重连、看门狗、设备热插拔回调。

---

## 2. 环境要求

| 项目 | 要求 |
| --- | --- |
| OS | Linux，内核需提供 V4L2 与 media controller |
| 编译器 | 支持 C++17 的 GCC/Clang |
| 采集节点 | 多平面流式采集（`V4L2_CAP_VIDEO_CAPTURE_MPLANE`），单平面 NV12 |
| `media-ctl` | 在 `PATH` 中；缺失时只能使用显式设备并关闭 sensor 配置 |
| 权限 | `/dev/video*` 可读写；`media-ctl -V` 通常需要 root |
| Qt | 仅 widgets 模块需要 Qt 5.15（Widgets + OpenGL） |
| GPU | 零拷贝需要驱动支持 `VIDIOC_EXPBUF` 与 `EGL_EXT_image_dma_buf_import` |

设备发现只保留“存在使能上游链路”的采集节点，因此 `rkcif_tools_id*`、
`rkcif-mipi-luma` 等辅助节点会被过滤掉。

---

## 3. 构建与安装

### 3.1 本机构建

```sh
cmake -S . -B build \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX=/opt/v4l-cam

cmake --build build -j"$(nproc)"
ctest --test-dir build --output-on-failure
cmake --install build
```

### 3.2 交叉编译（cpdevice aarch64）

```sh
cmake -S . -B build-aarch64 \
  -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/cpdevice-aarch64.cmake \
  -DCMAKE_BUILD_TYPE=Release

cmake --build build-aarch64 -j"$(nproc)"
```

工具链文件中的关键变量：

| 变量 | 含义 |
| --- | --- |
| `CPDEVICE_CROSS_ROOT` | 交叉工具链根目录 |
| `CPDEVICE_SYSROOT` | 目标 sysroot |
| `V4L_CAM_QMAKE_HINT` | 目标 Qt 的 qmake 路径（用于查找 Qt5） |

目标 sysroot 的 Qt 只有 qmake 安装、没有 `Qt5Config.cmake` 时，SDK 会通过
`cmake/FindV4lCamQt5.cmake` 调用 `qmake -query` 自动生成 imported targets，
无需修改厂商 sysroot。

### 3.3 CMake 选项

| 选项 | 默认 | 说明 |
| --- | --- | --- |
| `V4L_CAM_BUILD_WIDGETS` | `ON` | 构建 Qt 预览控件与预览示例 |
| `V4L_CAM_BUILD_EXAMPLES` | `ON` | 构建 3 个示例程序 |
| `V4L_CAM_BUILD_TESTS` | `ON` | 构建单元测试（交叉编译时自动跳过） |
| `BUILD_SHARED_LIBS` | `ON` | 构建共享库；关闭则构建静态库 |

### 3.4 安装产物

```text
<prefix>/include/v4l/camera/*.h
<prefix>/lib/libv4l-cam-core.so.2.0.0
<prefix>/lib/libv4l-cam-widgets.so.2.0.0
<prefix>/lib/cmake/V4lCam/V4lCamConfig.cmake
<prefix>/lib/cmake/V4lCam/V4lCamTargets.cmake
<prefix>/lib/pkgconfig/v4l-cam-core.pc
<prefix>/lib/pkgconfig/v4l-cam-widgets.pc
<prefix>/lib/v4l-cam.pri
```

CMake target：

- `v4l::Core`
- `v4l::Widgets`

---

## 4. 快速开始

### 4.1 最小 core 程序

```cpp
#include <v4l/camera/camera_manager.h>

#include <cstdio>

int main()
{
    v4l::camera::CameraManager camera(7); // 第 8 个可用节点
    camera.setFrameCallback([](v4l::camera::Frame frame) {
        // 消费帧；最后一个帧句柄析构时归还 buffer。
    });

    camera.setErrorCallback([](const v4l::camera::Error &error) {
        std::fprintf(stderr, "%s\n", error.message.c_str());
    });

    if (!camera.start()) {
        return 1;
    }
    // 应用继续运行并接收帧，然后停止。采满 30 帧的完整示例见 minimal-core。
    camera.stop();
    return 0;
}
```

### 4.2 Qt 预览窗口

参见 [`examples/preview-app/mainwindow.cpp`](../examples/preview-app/mainwindow.cpp)。
应用持有多个 `CameraManager`，在各自的帧回调中调用 `view.submitFrame(cell, frame)`。
停止预览时先同步禁止提交帧，再在 GUI 线程 `view.clear()`，最后停止采集。

### 4.3 单通道 `VideoSource`

```cpp
#include <v4l/camera/device_enumerator.h>
#include <v4l/camera/video_source.h>

auto devices = v4l::camera::DeviceEnumerator::enumerate();

v4l::camera::VideoSource source;
source.setFrameCallback([](v4l::camera::Frame frame) {
    // frame.data() / frame.dmaBufFd()
});
source.setErrorCallback([](const v4l::camera::Error &error) {
    // error.code / error.message
});

v4l::camera::CaptureConfig config;
config.width = 1280;
config.height = 720;
source.start(devices.front().videoNode, config);
// ...
source.stop();
```

---

## 5. 核心概念

### 5.1 设备与发现

`DeviceInfo` 描述一个采集节点：

| 字段 | 含义 |
| --- | --- |
| `videoNode` | `/dev/videoN` |
| `mediaNode` | 该节点所属 media controller，如 `/dev/media0` |
| `sensorEntity` | 上游 sensor 实体名，如 `m00_b_nvp6158 3-0030` |
| `sensorPad` | sensor 输出 pad |
| `mbusFormat` | 该 pad 的 mbus 格式，如 `UYVY8_2X8` |
| `driver` / `card` | `VIDIOC_QUERYCAP` 信息 |
| `multiPlanar` | 是否支持多平面采集 |
| `captureEnabled` | 是否存在使能的上游链路 |

`isUsable()` 等价于 `hasSensor() && captureEnabled`，自动分配只使用 usable 节点。

发现流程：

1. 扫描 `/dev/video*`，用 `VIDIOC_QUERYCAP` 过滤出支持采集和流式 IO 的节点。
2. 扫描 `/dev/media*`，执行 `media-ctl -d <node> -p`。
3. 解析 entity、pad、link，从每个采集节点沿使能链路向上游找到 sensor。

### 5.2 按索引选设备

`CameraManager::devices()` 返回按 video 节点编号升序排列的 usable 节点，从 `0` 开始编号。
同一批实例可以传入同一份设备快照。`CameraManager::devices(paths)` 可显式指定路径顺序，
即使节点没有 sensor 信息也会尝试采集（并跳过 sensor 格式配置）。

### 5.3 Sensor 格式配置

`CameraManager::start()` 默认在启动采集前配置其上游 `(mediaNode, sensorEntity, sensorPad)`：

```text
media-ctl -d <mediaNode> -V '"<sensorEntity>":<pad> [fmt:<mbus>/<w>x<h> field:none]'
```

Android 构建会在命令前加上 `/system/xbin/su 0`，使用固件提供的 `su` 执行
`/vendor/bin/media-ctl`。

多个自动配置的实例共用一个上游 pad 时，相同格式复用；pad 正在使用时启动不同格式会报错。

不需要 SDK 配置格式时：

```cpp
config.configureSensorFormat = false;
```

### 5.4 BufferMode

| 模式 | 行为 |
| --- | --- |
| `Auto` | 先尝试 dma-buf 导出；失败后回退 CPU 拷贝 |
| `ZeroCopy` | 强制 dma-buf；驱动不支持则启动失败 |
| `Copy` | 只用 mmap + 拷贝；`Frame::data()` 有效 |

### 5.5 Frame

`Frame` 是引用计数句柄：

- 拷贝 `Frame` 会增加引用，不会复制图像数据。
- 最后一个句柄析构时，零拷贝 buffer 自动 `VIDIOC_QBUF` 归还，或释放拷贝内存。
- 可以跨线程传递，但零拷贝帧只能在共享同一 EGL display 的 GL 线程中导入。
- `release()` 只是丢弃当前句柄，不影响其他副本。

零拷贝帧：

```cpp
frame.isZeroCopy() == true
frame.dmaBufFd()   // dma-buf fd
frame.stride()     // 驱动行跨度
frame.data()       // nullptr
```

拷贝帧：

```cpp
frame.isZeroCopy() == false
frame.data()       // packed NV12，stride == width
frame.stride()     // == width
```

`streamGeneration()` 与 `bufferIndex()` 用于缓存 EGLImage：

- 每次 `VideoSource::start()` 成功，generation 递增。
- 消费端应以 `(channel, streamGeneration, bufferIndex, fd)` 作为缓存键；
  分辨率切换后 generation 变化，旧 EGLImage 必须销毁重建。

### 5.6 状态机

```text
Idle ──► Starting ──► Streaming ──► Stopped
                          │
                          └────────► Error
```

- `channel == -1` 的状态回调表示会话级错误（无设备、`media-ctl` 失败、无通道启动成功）。
- `stats(channel).state` 返回当前状态。
- 单个通道失败不会阻止其他通道继续启动（除非 sensor 格式配置失败）。

### 5.7 错误模型

```cpp
struct Error {
    ErrorCode code;
    std::string message;
    bool isError() const;
    explicit operator bool() const;
};
```

| ErrorCode | 含义 |
| --- | --- |
| `InvalidArgument` | 配置/参数非法 |
| `DeviceNotFound` | 没有可用采集节点 |
| `DeviceOpenFailed` | 无法打开设备节点 |
| `DeviceCapability` | 不支持多平面流式采集 |
| `FormatUnsupported` | 驱动不接受目标 NV12 分辨率/几何 |
| `BufferSetupFailed` | REQBUFS / QUERYBUF / EXPBUF / mmap / QBUF 失败 |
| `StreamFailed` | STREAMON、poll、DQBUF 失败或通道无法启动 |
| `MediaCtlFailed` | `media-ctl` 启动失败、超时或退出码非 0 |
| `NotRunning` | 当前状态不允许该操作 |
| `Internal` | 内部错误 |

---

## 6. API 参考

### 6.1 `types.h`

#### `enum class BufferMode`

- `Auto` / `ZeroCopy` / `Copy`，见 5.4。

#### `enum class ChannelState`

- `Idle` / `Starting` / `Streaming` / `Stopped` / `Error`。

#### `enum class ErrorCode`

见 5.7。

#### `struct CaptureConfig`

| 字段 | 默认 | 说明 |
| --- | --- | --- |
| `width` | 1280 | 采集宽度 |
| `height` | 720 | 采集高度 |
| `format` | `PixelFormat::Nv12` | v1 仅支持 NV12 |
| `bufferMode` | `BufferMode::Auto` | 缓冲模式 |
| `bufferCount` | 4 | 驱动缓冲数量，小于 2 会被修正为 2 |

`isValid()` 检查宽高、缓冲数和格式。

#### `struct ChannelStats`

| 字段 | 说明 |
| --- | --- |
| `channel` | 通道号 |
| `state` | 当前状态 |
| `frames` | 已出队帧数（包括未交付给消费者的帧） |
| `dropped` | 未交付给消费者的帧数 |
| `width` / `height` | 当前采集尺寸 |
| `zeroCopy` | 是否使用零拷贝 |
| `lastError` | 最近一次错误 |

#### 辅助函数

```cpp
const char *toString(ChannelState state) noexcept;
const char *toString(ErrorCode code) noexcept;
```

### 6.2 `log.h`

```cpp
enum class LogLevel { Debug, Info, Warning, Error };
using LogSink = std::function<void(LogLevel, const std::string &)>;

void setLogSink(LogSink sink);
void logMessage(LogLevel level, const std::string &message);
```

- 全局日志 sink，可能从采集线程调用，必须线程安全。
- 传入空函数恢复默认行为：Warning/Error 输出到 stderr。
- 默认不输出 Debug/Info。

示例：

```cpp
v4l::camera::setLogSink([](v4l::camera::LogLevel level,
                               const std::string &message) {
    // 转发到应用自己的日志系统
});
```

### 6.3 `DeviceEnumerator`

```cpp
static std::vector<DeviceInfo> enumerate();
```

- 同步、阻塞；会为每个 `/dev/media*` 执行一次 `media-ctl -p`。
- `media-ctl` 不在 `PATH` 时，仍返回 video 节点，但 `captureEnabled == false`。

### 6.4 `SensorConfigurator`

```cpp
static std::vector<std::string> buildCommand(const DeviceInfo &info,
                                             int width, int height);

static bool execute(const std::vector<std::string> &command,
                    Error *error = nullptr);

static bool apply(const std::vector<DeviceInfo> &devices,
                  int width, int height,
                  Error *error = nullptr);
```

- `buildCommand()`：无 sensor 或参数非法时返回空 vector。
- `execute()`：超时 10 秒；失败时填入 `ErrorCode::MediaCtlFailed`。
- `apply()`：按 `(mediaNode, sensorEntity, sensorPad)` 去重。

### 6.5 `Frame`

```cpp
bool isValid() const noexcept;
int width() const noexcept;
int height() const noexcept;
unsigned int stride() const noexcept;
const std::uint8_t *data() const noexcept;
int dmaBufFd() const noexcept;
bool isZeroCopy() const noexcept;
std::uint64_t streamGeneration() const noexcept;
int bufferIndex() const noexcept;
void release() noexcept;
```

- 默认构造的 `Frame` 无效：`isValid() == false`，宽高为 0，`data() == nullptr`，
  `dmaBufFd() == -1`。
- `release()` 后当前句柄失效，其他副本仍有效。

### 6.6 `VideoSource`

```cpp
using FrameCallback = std::function<void(Frame frame)>;
using ErrorCallback = std::function<void(const Error &error)>;

VideoSource();
~VideoSource();

bool start(const std::string &devicePath, const CaptureConfig &config);
void stop();

bool isRunning() const noexcept;
int width() const noexcept;
int height() const noexcept;
bool isZeroCopy() const noexcept;
std::uint64_t streamGeneration() const noexcept;
ChannelStats stats() const;

void setFrameCallback(FrameCallback callback);
void setErrorCallback(ErrorCallback callback);
```

说明：

- `start()` 内部串行化，若已在运行会先停止再重启。
- `Auto` 模式失败会回退 `Copy`；`ZeroCopy` 模式失败直接返回 `false` 并触发错误回调。
- `stop()` 会等待采集线程退出（poll 超时最大 1 秒）。
- `width()/height()` 在停止后归零。
- 错误回调可能在调用 `start()` 的线程或采集线程触发。

### 6.7 `CameraManager`

#### `struct Config`

| 字段 | 默认 | 说明 |
| --- | --- | --- |
| `capture` | `CaptureConfig{}` | 尺寸、缓冲模式、缓冲数等采集参数 |
| `configureSensorFormat` | `true` | 是否调用 `media-ctl` |

#### 方法

| 方法 | 说明 | 阻塞 |
| --- | --- | --- |
| `CameraManager(index)` | 发现设备并绑定指定位置 | 是 |
| `CameraManager(index, devices)` | 从已有列表中绑定指定位置 | 否 |
| 静态 `devices(paths = {})` | 发现可用设备，或按指定路径补充元数据 | 是 |
| `bool start()` / `bool start(const Config &)` | 只启动本路。失败详情见错误回调或 `stats().lastError` | 是 |
| `void stop()` | 停止本路并等待线程退出 | 是 |
| `isRunning()` / `stats()` | 本路状态和统计 | 否 |
| `index()` / `device()` | 选中的索引和设备信息 | 否 |
| `setFrameCallback()` / `setErrorCallback()` | 分别设置本路的帧和错误回调 | 否 |

### 6.8 `CameraGridView`

```cpp
explicit CameraGridView(QWidget *parent = nullptr);

void submitFrame(int cell, Frame frame);
void setGrid(int columns, int rows);

int columns() const;
int rows() const;
int channelCount() const;    // columns * rows

void clear();
```

- 默认网格为 4×2。
- `submitFrame()` 可从采集线程调用，网格位置由应用指定。
- 停止提交后，在 GUI 线程调用 `clear()` 释放帧和 GL 资源，再停止采集。
- 每个通道保留最新一帧用于重绘；零拷贝模式下会持有一个驱动 buffer。

### 6.9 在 Qt 中显示错误

将 `CameraManager::ErrorCallback` 的 UI 更新用 `QMetaObject::invokeMethod` 和
`Qt::QueuedConnection` 投递到 GUI 线程。

---

## 7. 使用指南

### 7.1 线程模型

| 操作/回调 | 执行线程 |
| --- | --- |
| `start/stop` | 每个实例内串行化 |
| `FrameCallback` | 对应通道的采集线程 |
| `ErrorCallback` | 采集线程，或调用 `start()` 的线程 |
| `CameraGridView::paintGL` | Qt GUI 线程 |

禁止事项：

- 不要在回调里调用 `start()`、`stop()` 或销毁 `CameraManager`（可能自锁）。
- 停止向 widget 提交帧后才能销毁 widget。

### 7.2 零拷贝帧导入 EGLImage

> 下面的 EGL/GLES 扩展函数是伪代码写法；实际工程中请通过
> `eglGetProcAddress()` 或 Qt 的上下文函数解析器获取函数指针。

```cpp
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2ext.h>

#ifndef DRM_FORMAT_NV12
#define DRM_FORMAT_NV12 0x3231564E
#endif

// 在拥有 EGL context 的线程执行
void drawFrame(const v4l::camera::Frame &frame, GLuint texture, EGLDisplay display)
{
    if (!frame.isZeroCopy() || frame.dmaBufFd() < 0) {
        return;
    }

    const unsigned int uvOffset =
        frame.stride() * static_cast<unsigned int>(frame.height());

    EGLint attributes[] = {
        EGL_WIDTH, frame.width(),
        EGL_HEIGHT, frame.height(),
        EGL_LINUX_DRM_FOURCC_EXT, DRM_FORMAT_NV12,
        EGL_DMA_BUF_PLANE0_FD_EXT, frame.dmaBufFd(),
        EGL_DMA_BUF_PLANE0_OFFSET_EXT, 0,
        EGL_DMA_BUF_PLANE0_PITCH_EXT, static_cast<EGLint>(frame.stride()),
        EGL_DMA_BUF_PLANE1_FD_EXT, frame.dmaBufFd(),
        EGL_DMA_BUF_PLANE1_OFFSET_EXT, static_cast<EGLint>(uvOffset),
        EGL_DMA_BUF_PLANE1_PITCH_EXT, static_cast<EGLint>(frame.stride()),
        EGL_NONE,
    };

    EGLImageKHR image = eglCreateImageKHR(
        display, EGL_NO_CONTEXT, EGL_LINUX_DMA_BUF_EXT, nullptr, attributes);
    if (image == EGL_NO_IMAGE_KHR) {
        return;
    }

    glBindTexture(GL_TEXTURE_EXTERNAL_OES, texture);
    glEGLImageTargetTexture2DOES(GL_TEXTURE_EXTERNAL_OES, image);

    // ... 采样并绘制 ...

    eglDestroyImageKHR(display, image);
}
```

性能提示：

- 每帧创建/销毁 EGLImage 开销较大。建议按
  `(streamGeneration, bufferIndex, fd)` 缓存 EGLImage，generation 或 fd 变化时重建。
- 实际渲染时 `frame` 至少要存活到绘制命令提交；部分驱动在采样完成前需要 buffer 保持有效。
- `CameraGridView` 已实现上述缓存，可直接使用。

### 7.3 CPU 拷贝模式

```cpp
config.capture.bufferMode = v4l::camera::BufferMode::Copy;
```

- `Frame::data()` 是 packed NV12，`stride == width`。
- 不需要 EGL/GL 环境，适合录像、算法处理、无 GPU 场景。
- 每帧有一次内存拷贝和一次 `FrameState` 分配；高帧率场景建议评估开销。

### 7.4 分辨率切换

```cpp
// 已释放本路零拷贝帧后，停止并以新配置启动同一设备。
camera.stop();
config.capture.width = 1920;
config.capture.height = 1080;
camera.start(config);
```

切换后：

- 帧计数从 0 重新开始。
- `Frame::streamGeneration()` 递增，消费端应使旧 EGLImage 缓存失效。
- 预览控件应在停止提交帧后、停流前调用 `clear()`。

### 7.5 错误处理建议

```cpp
camera.setErrorCallback([](const v4l::camera::Error &error) {
    // 处理这一路的启动或采集错误。
});
```

`VideoSource` 的 `start()` 返回 `false` 时，错误信息通过 `ErrorCallback` 提供；
若没有设置错误回调，默认日志会输出到 stderr。

### 7.6 日志

```cpp
v4l::camera::setLogSink(
    [](v4l::camera::LogLevel level, const std::string &message) {
        // 自行决定级别过滤和落盘
    });
```

Debug 级别包含设备发现拓扑和 `media-ctl` 命令，适合排障时临时开启。

---

## 8. 集成到其他工程

### 8.1 CMake（core）

```cmake
find_package(V4lCam 2.0 REQUIRED)

add_executable(my_tool main.cpp)
target_link_libraries(my_tool PRIVATE v4l::Core)
```

```sh
cmake -S . -B build -DCMAKE_PREFIX_PATH=/opt/v4l-cam
```

### 8.2 CMake（widgets）

```cmake
find_package(V4lCam 2.0 REQUIRED)
find_package(Qt5 REQUIRED COMPONENTS Core Gui Widgets)

add_executable(my_app main.cpp)
target_link_libraries(my_app PRIVATE v4l::Widgets Qt5::Widgets)
```

### 8.3 pkg-config

```sh
pkg-config --cflags --libs v4l-cam-core
pkg-config --cflags --libs v4l-cam-widgets
```

### 8.4 qmake

```pro
CONFIG += c++17
include(/opt/v4l-cam/lib/v4l-cam.pri)

# 需要预览控件时
CONFIG += v4l_cam_widgets
```

### 8.5 Qt5 没有 CMake 包时

```cmake
list(APPEND CMAKE_MODULE_PATH "/opt/v4l-cam/lib/cmake/V4lCam")
include(FindV4lCamQt5)
v4l_cam_find_qt5_via_qmake()
```

必要时设置 `V4L_CAM_QMAKE_HINT` 指向目标 Qt 的 qmake。

---

## 9. 示例程序

| 程序 | 说明 |
| --- | --- |
| `V4lCamPreview` | 8 路 Qt 预览，支持 Start/Stop、720p/1080p |
| `v4l-cam-headless-capture` | 无 Qt；可做产线自测，支持设备覆盖和帧数阈值 |
| `v4l-cam-minimal-core` | 最小 core 使用示例：发现 + 单路采集 |

`V4lCamPreview` 保留原有 CLI：

```sh
./V4lCamPreview
./V4lCamPreview --autostart --frames 30
./V4lCamPreview --resolution 1080 --autostart --frames 30
./V4lCamPreview --devices /dev/video0,/dev/video1 --autostart --frames 30
```

`v4l-cam-headless-capture` 选项：

| 选项 | 说明 |
| --- | --- |
| `--device` / `--devices <paths>` | 设备覆盖，可重复或逗号分隔 |
| `--resolution <720\|1080>` | 分辨率，默认 720 |
| `--frames <count>` | 每通道成功阈值，默认 30 |
| `--help` | 帮助 |

退出码：

| 程序 | 0 | 1 | 2 |
| --- | --- | --- | --- |
| `V4lCamPreview` | 成功 | 参数错误 | 超时 |
| `v4l-cam-headless-capture` | 成功 | 参数错误 | 超时 |

---

## 10. 故障排查

| 现象 | 原因 | 处理 |
| --- | --- | --- |
| `No capture devices found` | `media-ctl` 缺失、拓扑无使能链路、权限不足 | 检查 `media-ctl -d /dev/media0 -p`；确认 root 权限 |
| `media-ctl failed (rc=1)` / `Device or resource busy` | 设备被其他进程占用 | 先停止其他采集程序 |
| 画面纯蓝/纯黑 | 摄像头无信号 | 用 `v4l2-ctl --stream-to` 抓原始帧确认 |
| 1080p 部分通道 0 帧 | 设备带宽/CSI-2 通道限制 | 降低分辨率或减少通道；用旧版程序做 A/B |
| `QOpenGLWidget is not supported on this platform` | 使用了 offscreen 平台 | 用真实 X/Wayland 显示运行预览 |
| 交叉构建找不到 Qt5 | sysroot 无 Qt5 CMake 包 | 使用 SDK 的 toolchain 文件或设置 `V4L_CAM_QMAKE_HINT` |
| 运行时报 `libv4l-cam-core.so.2` 找不到 | 未设置库路径 | 设置 `LD_LIBRARY_PATH` 或安装到系统库目录 |
| `Frame` 回调后再使用 fd 崩溃 | 零拷贝帧跨 `stop()` 持有 | 停止前释放帧；使用拷贝模式或先 `clear()` |
| 一个通道失败但其他正常 | 设备/链路问题 | 通过 `stats(ch).lastError` 定位 |

---

## 11. 版本与 ABI

- 版本宏：`V4L_CAM_VERSION_MAJOR/MINOR/PATCH`、`V4L_CAM_VERSION_STRING`
- 运行时：`v4l::camera::versionString()`
- SONAME：`libv4l-cam-core.so.2`、`libv4l-cam-widgets.so.2`
- `find_package(V4lCam 2.0)` 使用 `SameMajorVersion` 兼容策略。

ABI 说明：

- 公共类使用 PIMPL，隐藏实现符号；新增方法可以保持二进制兼容，删除/改签名不可以。
- core 公共接口使用 C++17 标准库类型，跨编译器/标准库版本不保证二进制兼容；
  发布时应配套相同工具链（或至少相同 ABI）编译。
- widgets 的 ABI 与 Qt 5.15 绑定。
- 当前不提供稳定 C ABI。

---

## 12. 限制与后续

已知限制：

1. 采集使用 V4L2；Rockchip Android 板卡的 vendor `media-ctl` 适配见
   [README](../README.md#rockchip-android-板卡)，不支持 Android Camera2。
2. 仅 NV12、多平面单平面采集。
3. `media-ctl` 为外部进程依赖；格式配置通常需要 root。Android 上通过固件提供的
   `/system/xbin/su` 执行，缺少 `su` 时发现和配置都会失败。
4. 每个 `CameraManager` 只支持一个帧回调。
5. 零拷贝帧不能跨 `stop()` 使用。
6. 拷贝模式每帧分配缓冲，未做 buffer pool。

建议的后续增强：

- 真实摄像头画面验收与 1080p 全通道能力排查。
- 拷贝模式 buffer pool。
- 多消费者帧订阅。
- 直接 `MEDIA_IOC_*` ioctl 后端，去除 `media-ctl` 进程依赖。
- C ABI / JNI 包装。
- CI：桌面单测 + 交叉构建 + 安装树消费者测试。
