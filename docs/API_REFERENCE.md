# v4l-cam SDK 接口文档

- SDK 版本：2.0.0
- 命名空间：`v4l::camera`
- 语言标准：C++17
- 头文件根目录：`include/v4l/camera/`
- 适用平台：Linux V4L2（aarch64 / x86_64）
- 生成时间：2026-10-20

本文档按头文件和类列出公共接口，包含签名、参数、返回值、线程约束和错误语义。
使用教程和完整示例见 [SDK_GUIDE.md](SDK_GUIDE.md)，集成方式见
[INTEGRATION.md](INTEGRATION.md)。

---

## 1. 约定

| 记号 | 含义 |
| --- | --- |
| `V4L_CAM_API` | 导出宏；使用方无需手动定义，包含头文件即可 |
| `noexcept` | 承诺不抛异常 |
| 阻塞 | 调用可能等待设备/子进程/采集线程，不建议在 GUI 线程长时间调用 |
| 回调线程 | 回调实际执行的线程 |

所有公共 API 均**不抛异常**。可失败的操作通过 `bool` 返回值和 `Error` 结构报告错误。

---

## 2. 头文件与模块

| 头文件 | 模块 | 依赖 |
| --- | --- | --- |
| `v4l/camera/types.h` | core | 标准库 |
| `v4l/camera/version.h` | core | 标准库 |
| `v4l/camera/log.h` | core | 标准库 |
| `v4l/camera/device_enumerator.h` | core | types |
| `v4l/camera/sensor_configurator.h` | core | types |
| `v4l/camera/frame.h` | core | 标准库 |
| `v4l/camera/video_source.h` | core | frame、types |
| `v4l/camera/camera_manager.h` | core | frame、types |
| `v4l/camera/camera_grid_view.h` | widgets | Qt5 Widgets/OpenGL、frame |

所有 core 头文件都只包含标准库，不包含 Qt。

---

## 3. 版本与导出

### 3.1 版本宏（`version.h`）

```cpp
#define V4L_CAM_VERSION_MAJOR 2
#define V4L_CAM_VERSION_MINOR 0
#define V4L_CAM_VERSION_PATCH 0
#define V4L_CAM_VERSION_STRING "2.0.0"

namespace v4l::camera {
V4L_CAM_API const char *versionString() noexcept;
}
```

| 接口 | 返回 | 说明 |
| --- | --- | --- |
| `versionString()` | `"2.0.0"` | 运行时版本字符串，指针静态有效 |

### 3.2 导出宏（`export.h`）

```cpp
#define V4L_CAM_API          // 由构建系统设置可见性
#define V4L_CAM_HIDDEN       // 内部使用，不对外
```

### 3.3 共享库

| 库 | SONAME |
| --- | --- |
| core | `libv4l-cam-core.so.2` |
| widgets | `libv4l-cam-widgets.so.2` |

---

## 4. 基础类型（`types.h`）

### 4.1 `enum class PixelFormat`

| 枚举值 | 说明 |
| --- | --- |
| `Nv12` | 单平面 NV12（v1 唯一支持的格式） |
| `Unknown` | 保留值 |

### 4.2 `enum class BufferMode`

| 枚举值 | 说明 |
| --- | --- |
| `Auto` | 先尝试 dma-buf 零拷贝；失败回退 CPU 拷贝 |
| `ZeroCopy` | 强制 dma-buf；驱动不支持时启动失败 |
| `Copy` | mmap + CPU 拷贝；`Frame::data()` 有效 |

### 4.3 `enum class ChannelState`

| 枚举值 | 说明 |
| --- | --- |
| `Idle` | 空闲；通道未分配设备或尚未启动 |
| `Starting` | 正在启动 |
| `Streaming` | 正在出帧 |
| `Stopped` | 已停止 |
| `Error` | 出错 |

### 4.4 `enum class ErrorCode`

| 枚举值 | 说明 |
| --- | --- |
| `None` | 无错误 |
| `InvalidArgument` | 参数/配置非法 |
| `DeviceNotFound` | 没有可用采集设备 |
| `DeviceOpenFailed` | 打开设备节点失败 |
| `DeviceCapability` | 设备不支持所需能力（多平面流式采集等） |
| `FormatUnsupported` | 驱动不接受目标格式/分辨率/缓冲几何 |
| `BufferSetupFailed` | REQBUFS / QUERYBUF / EXPBUF / mmap / QBUF 失败 |
| `StreamFailed` | STREAMON、poll、DQBUF 失败或通道无法启动 |
| `MediaCtlFailed` | `media-ctl` 启动失败、超时或退出码非 0 |
| `NotRunning` | 当前状态不允许该操作 |
| `Internal` | 内部错误 |

### 4.5 `struct Error`

```cpp
struct Error {
    ErrorCode code = ErrorCode::None;
    std::string message;

    bool isError() const noexcept;
    explicit operator bool() const noexcept;
    void clear() noexcept;
};
```

| 成员 | 说明 |
| --- | --- |
| `code` | 错误码 |
| `message` | 可读错误信息 |
| `isError()` | `code != ErrorCode::None` |
| `operator bool()` | 与 `isError()` 等价 |
| `clear()` | 重置为无错误 |

### 4.6 `struct DeviceInfo`

```cpp
struct DeviceInfo {
    std::string videoNode;
    std::string mediaNode;
    std::string sensorEntity;
    int sensorPad = -1;
    std::string mbusFormat;

    std::string driver;
    std::string card;
    bool multiPlanar = false;
    bool captureEnabled = false;

    bool hasSensor() const noexcept;
    bool isUsable() const noexcept;
};
```

| 字段/方法 | 说明 |
| --- | --- |
| `videoNode` | 采集节点，如 `/dev/video0` |
| `mediaNode` | 所属 media controller，如 `/dev/media0` |
| `sensorEntity` | 上游 sensor 实体名，如 `m00_b_nvp6158 3-0030` |
| `sensorPad` | sensor 输出 pad；未知为 -1 |
| `mbusFormat` | 该 pad 的 mbus 格式，如 `UYVY8_2X8` |
| `driver` / `card` | `VIDIOC_QUERYCAP` 信息 |
| `multiPlanar` | 是否支持 `V4L2_CAP_VIDEO_CAPTURE_MPLANE` |
| `captureEnabled` | 是否存在使能的上游链路 |
| `hasSensor()` | `sensorEntity` 非空且 `sensorPad >= 0` |
| `isUsable()` | `hasSensor() && captureEnabled` |

### 4.7 `struct CaptureConfig`

```cpp
struct CaptureConfig {
    int width = 1280;
    int height = 720;
    PixelFormat format = PixelFormat::Nv12;
    BufferMode bufferMode = BufferMode::Auto;
    int bufferCount = 4;

    bool isValid() const noexcept;
};
```

| 字段 | 默认 | 约束 |
| --- | --- | --- |
| `width` | 1280 | `> 0` |
| `height` | 720 | `> 0` |
| `format` | `Nv12` | v1 仅支持 `Nv12` |
| `bufferMode` | `Auto` | 见 4.2 |
| `bufferCount` | 4 | `>= 2`；实现会限制到 `[2, 32]` |

`isValid()`：宽高有效、`bufferCount >= 2`、格式为 NV12。

### 4.8 `struct ChannelStats`

```cpp
struct ChannelStats {
    int channel = -1;
    ChannelState state = ChannelState::Idle;
    int frames = 0;
    int dropped = 0;
    int width = 0;
    int height = 0;
    bool zeroCopy = false;
    Error lastError;
};
```

| 字段 | 说明 |
| --- | --- |
| `channel` | 通道号 |
| `state` | 当前状态 |
| `frames` | 已出队帧数（包括未交付给消费者的帧） |
| `dropped` | 未交付给消费者的帧数 |
| `width` / `height` | 当前采集尺寸 |
| `zeroCopy` | 是否使用零拷贝 |
| `lastError` | 最近一次错误 |

### 4.9 辅助函数

```cpp
V4L_CAM_API const char *toString(ChannelState state) noexcept;
V4L_CAM_API const char *toString(ErrorCode code) noexcept;
```

返回静态字符串，如 `"Streaming"`、`"MediaCtlFailed"`。

---

## 5. 日志接口（`log.h`）

```cpp
enum class LogLevel { Debug, Info, Warning, Error };

using LogSink = std::function<void(LogLevel level, const std::string &message)>;

V4L_CAM_API void setLogSink(LogSink sink);
V4L_CAM_API void logMessage(LogLevel level, const std::string &message);
```

| 接口 | 说明 |
| --- | --- |
| `setLogSink(sink)` | 安装进程级日志回调；传入空函数恢复默认 |
| `logMessage(level, message)` | 向当前 sink 输出一条日志 |

约定：

- sink 可能从采集线程调用，必须线程安全。
- 未安装 sink 时，仅 `Warning` / `Error` 输出到 `stderr`。
- `Debug` 级别包含设备拓扑和 `media-ctl` 命令，适合排障。

---

## 6. `DeviceEnumerator`（`device_enumerator.h`）

```cpp
class V4L_CAM_API DeviceEnumerator {
public:
    static std::vector<DeviceInfo> enumerate();
};
```

| 接口 | 返回 | 说明 |
| --- | --- | --- |
| `enumerate()` | `std::vector<DeviceInfo>` | 扫描 `/dev/video*` 并解析所有 `/dev/media*` 拓扑 |

行为：

- 同步、阻塞；每个 media 节点执行一次 `media-ctl -d <node> -p`，超时 5 秒。
- Android 构建会在命令前加上 `/system/xbin/su 0`，通过固件提供的 `su` 执行。
- `media-ctl` 不存在或失败时，仍然返回 video 节点，但 `captureEnabled == false`。
- 返回结果按 video 节点编号升序排列。

---

## 7. `SensorConfigurator`（`sensor_configurator.h`）

```cpp
class V4L_CAM_API SensorConfigurator {
public:
    static std::vector<std::string> buildCommand(const DeviceInfo &info,
                                                 int width, int height);

    static bool execute(const std::vector<std::string> &command,
                        Error *error = nullptr);

    static bool apply(const std::vector<DeviceInfo> &devices,
                      int width, int height,
                      Error *error = nullptr);
};
```

| 接口 | 返回 | 说明 |
| --- | --- | --- |
| `buildCommand(info, w, h)` | argv 列表 | 生成 `media-ctl -d <media> -V '"<entity>":<pad> [fmt:<mbus>/<w>x<h> field:none]'` |
| `execute(command, error)` | 成功/失败 | 执行命令，超时 10 秒；失败填入 `MediaCtlFailed` |
| `apply(devices, w, h, error)` | 成功/失败 | 对每个不同 `(mediaNode, sensorEntity, sensorPad)` 执行一次 |

补充：

- `info` 没有 sensor（`hasSensor() == false`）或参数非法时，`buildCommand()` 返回空列表。
- 默认 mbus 格式为 `UYVY8_2X8`；`info.mbusFormat` 非空时使用该值。
- Android 构建的命令以 `/system/xbin/su 0 /vendor/bin/media-ctl` 开头。
- `apply()` 会跳过没有 sensor 信息的设备。
- 失败时 `error->message` 优先使用 `media-ctl` 的 stderr。

---

## 8. `Frame`（`frame.h`）

```cpp
class V4L_CAM_API Frame {
public:
    Frame() noexcept;
    ~Frame();
    Frame(const Frame &) noexcept;
    Frame &operator=(const Frame &) noexcept;
    Frame(Frame &&) noexcept;
    Frame &operator=(Frame &&) noexcept;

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
};
```

| 接口 | 返回 | 说明 |
| --- | --- | --- |
| `isValid()` | 是否有帧 | 默认构造的 Frame 为无效 |
| `width()` / `height()` | 像素尺寸 | 无效帧返回 0 |
| `stride()` | 行跨度 | 拷贝模式等于 `width()` |
| `data()` | NV12 数据指针 | 仅拷贝模式非空；紧凑排列 |
| `dmaBufFd()` | dma-buf fd | 仅零拷贝模式有效；无效返回 -1 |
| `isZeroCopy()` | 是否零拷贝 | — |
| `streamGeneration()` | 采集代次 | 每次 `VideoSource::start()` 成功递增 |
| `bufferIndex()` | 驱动 buffer 槽位 | 用于缓存 EGLImage |
| `release()` | 无 | 丢弃当前句柄；其他副本仍有效 |

生命周期：

- `Frame` 可拷贝；拷贝只增加引用计数，不复制图像数据。
- 最后一个句柄析构或 `release()` 后，零拷贝 buffer 自动 `QBUF`，拷贝数据释放。
- `Frame` 句柄本身可跨线程拷贝/销毁；帧数据是只读的。
- 零拷贝帧不能跨 `VideoSource::stop()` 持有：fd 会随采集源关闭。
  预览控件应在停止前 `clear()`。

---

## 9. `VideoSource`（`video_source.h`）

```cpp
class V4L_CAM_API VideoSource {
public:
    using FrameCallback = std::function<void(Frame frame)>;
    using ErrorCallback = std::function<void(const Error &error)>;

    VideoSource();
    ~VideoSource();

    VideoSource(const VideoSource &) = delete;
    VideoSource &operator=(const VideoSource &) = delete;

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
};
```

| 接口 | 返回 | 阻塞 | 说明 |
| --- | --- | --- | --- |
| `start(device, config)` | 成功/失败 | 是 | 打开节点、配置 NV12、申请 buffer、启动采集线程 |
| `stop()` | 无 | 是 | 停止采集并等待线程退出（poll 超时最大 1 秒） |
| `isRunning()` | 是否运行 | 否 | — |
| `width()` / `height()` | 当前尺寸 | 否 | 停止后归零 |
| `isZeroCopy()` | 是否零拷贝 | 否 | — |
| `streamGeneration()` | 采集代次 | 否 | 每次成功 start 递增 |
| `stats()` | `ChannelStats` | 否 | 帧数、丢帧、尺寸、模式 |
| `setFrameCallback(cb)` | 无 | 否 | 单消费者；空函数表示丢弃帧 |
| `setErrorCallback(cb)` | 无 | 否 | 错误回调 |

行为：

- `start()` 内部串行化；如果已经在运行，会先停止再重启。
- `BufferMode::Auto`：零拷贝配置失败时自动清理并回退拷贝模式。
- `BufferMode::ZeroCopy`：失败直接返回 `false`。
- `BufferMode::Copy`：不触碰 dma-buf。
- 错误回调可能在调用 `start()` 的线程或采集线程触发。
- 没有 frame callback 时，帧仍会出队并计入 `frames`，同时计入 `dropped`。

线程约束：

- 不要在 frame/error 回调中调用 `stop()` 或 `start()`。
- 回调线程为采集线程；`Frame` 可以转交其他线程。

---

## 10. `CameraManager`（`camera_manager.h`）

```cpp
class V4L_CAM_API CameraManager {
public:
    struct Config {
        CaptureConfig capture;
        bool configureSensorFormat = true;
    };
    using FrameCallback = std::function<void(Frame frame)>;
    using ErrorCallback = std::function<void(const Error &error)>;

    explicit CameraManager(int index);
    CameraManager(int index, const std::vector<DeviceInfo> &devices);
    ~CameraManager();
    static std::vector<DeviceInfo> devices(const std::vector<std::string> &paths = {});
    int index() const noexcept;
    const DeviceInfo &device() const noexcept;
    bool start();
    bool start(const Config &config);
    void stop();
    bool isRunning() const noexcept;
    ChannelStats stats() const;
    void setFrameCallback(FrameCallback callback);
    void setErrorCallback(ErrorCallback callback);
};
```

- `index` 从 0 开始，索引定位的是列表位置，不是 `/dev/videoN` 的 N。无效索引在 `start()` 时报告错误。
- `devices()` 会重新发现设备，只返回 `isUsable()` 为 true 的节点，按视频节点编号升序。`devices(paths)` 保留给定路径和顺序，并补充能找到的拓扑信息。
- 传入已有设备列表可省去重复发现。构造函数复制选中的 `DeviceInfo`，后续启停不会重新选择。
- `start(config)` 只启动本实例；已在运行时返回 `true`。切换配置需先 `stop()`；`stop()` 等待本路采集线程退出。
- 自动配置的多个实例共享同一上游 pad 时复用相同格式；不同格式会在启动时返回 `FormatUnsupported`。
- `stats().channel` 为选中的索引；`stats().lastError` 记录本路最近的错误。每个实例可设置一个帧回调和一个错误回调。

---

## 11. `CameraGridView`（`camera_grid_view.h`，widgets）

```cpp
class V4L_CAM_API CameraGridView : public QOpenGLWidget,
                                          protected QOpenGLFunctions {
    Q_OBJECT
public:
    explicit CameraGridView(QWidget *parent = nullptr);
    ~CameraGridView() override;

    void submitFrame(int cell, Frame frame);
    void setGrid(int columns, int rows);

    int columns() const;
    int rows() const;
    int channelCount() const;

    void clear();
};
```

| 接口 | 说明 |
| --- | --- |
| `CameraGridView(parent)` | 默认网格 4×2 |
| `submitFrame(cell, frame)` | 向指定格子提交帧；从 0 开始，线程安全 |
| `setGrid(cols, rows)` | 设置网格；参数 `< 1` 时忽略 |
| `columns()` / `rows()` | 当前网格 |
| `channelCount()` | `columns * rows` |
| `clear()` | 丢弃待绘制帧并释放纹理/EGLImage |

约束：

- 应用负责设置帧回调和网格位置。销毁控件前应停止提交；停流前在 GUI 线程 `clear()`，释放缓存的零拷贝帧。
- 每个通道保留最新一帧；零拷贝模式下会占用一个驱动 buffer。
- `initializeGL()` / `paintGL()` 为 Qt 重写接口，使用方不要直接调用。

---

## 12. Qt 错误通知

`CameraManager::ErrorCallback` 可能在采集线程触发。应用可以用 `QMetaObject::invokeMethod` 和
`Qt::QueuedConnection` 把更新界面的操作投递给 GUI 线程。

---

## 13. 回调与线程安全

| 对象/操作 | 线程 |
| --- | --- |
| `VideoSource::FrameCallback` | 该 source 的采集线程 |
| `VideoSource::ErrorCallback` | 采集线程或调用 `start()` 的线程 |
| `CameraManager::FrameCallback` | 本路采集线程 |
| `CameraManager::ErrorCallback` | 采集线程或调用 `start()` 的线程 |
| `CameraGridView::submitFrame` | 可从采集线程调用 |
| `CameraGridView::paintGL` | Qt GUI 线程 |
| `start/stop` | 每个实例内串行化 |

数据竞争说明：

- `Frame` 句柄可以跨线程拷贝/销毁；引用的图像数据只读。
- `CameraManager` / `VideoSource` 的统计和运行状态可以跨线程查询。
- 回调中不得调用会改变生命周期的接口。

---

## 14. 错误处理对照

| 场景 | 表现 |
| --- | --- |
| 配置非法或索引为负 | `start()` 返回 `false`；错误回调 `InvalidArgument` |
| 无可用设备 | `start()` 返回 `false`；`DeviceNotFound` |
| `media-ctl` 缺失/失败 | `start()` 返回 `false`；`MediaCtlFailed`，message 为 stderr |
| 设备被占用 | `DeviceOpenFailed` 或 `MediaCtlFailed`（busy） |
| 驱动不接受分辨率 | `FormatUnsupported` |
| expbuf 不可用（Auto） | 自动回退 Copy，不算错误 |
| expbuf 不可用（ZeroCopy） | `start()` 返回 `false`，`BufferSetupFailed` |
| 单通道启动失败 | 该通道 `Error`；其他通道继续 |
| 帧回调中停止 | 未定义行为，可能死锁，禁止 |

---

## 15. 参数默认值汇总

| 配置 | 字段 | 默认值 |
| --- | --- | --- |
| `CaptureConfig` | `width × height` | 1280×720 |
| `CaptureConfig` | `bufferMode` | `Auto` |
| `CaptureConfig` | `bufferCount` | 4 |
| `CameraManager::Config` | `capture` | `CaptureConfig` 默认值 |
| `CameraManager::Config` | `configureSensorFormat` | `true` |
| `CameraGridView` | 网格 | 4×2 |

---

## 16. ABI 与兼容性

- 公共类使用 PIMPL，隐藏实现符号；仅 `V4L_CAM_API` 导出。
- 增加方法/字段通常保持源码兼容；删除或修改签名不兼容。
- core 使用 C++17 标准库类型，跨编译器/标准库版本不保证二进制兼容。
- widgets 的 ABI 与 Qt 5.15 绑定。
- 当前不提供稳定 C ABI；如需跨语言调用，需要额外的 C/JNI 包装层。
- `find_package(V4lCam 2.0)` 使用 `SameMajorVersion` 兼容策略。

---

## 17. 公共符号索引

### core

```text
v4l::camera::versionString
v4l::camera::toString(ChannelState)
v4l::camera::toString(ErrorCode)
v4l::camera::setLogSink
v4l::camera::logMessage
v4l::camera::DeviceEnumerator::enumerate
v4l::camera::SensorConfigurator::buildCommand/execute/apply
v4l::camera::Frame::{isValid,width,height,stride,data,dmaBufFd,
                         isZeroCopy,streamGeneration,bufferIndex,release}
v4l::camera::VideoSource::{start,stop,isRunning,width,height,
                               isZeroCopy,streamGeneration,stats,
                               setFrameCallback,setErrorCallback}
v4l::camera::CameraManager::{devices,index,device,start,stop,isRunning,stats,
                            setFrameCallback,setErrorCallback}
```

### widgets

```text
v4l::camera::CameraGridView::{submitFrame,setGrid,columns,rows,
                                  channelCount,clear}
```
