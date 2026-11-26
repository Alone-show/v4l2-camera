# CPMedia Camera SDK 接口文档

- SDK 版本：1.0.0
- 命名空间：`cpmedia::camera`
- 语言标准：C++17
- 头文件根目录：`include/cpmedia/camera/`
- 适用平台：Linux V4L2（aarch64 / x86_64）
- 生成时间：2026-10-20

本文档按头文件和类列出公共接口，包含签名、参数、返回值、线程约束和错误语义。
使用教程和完整示例见 [SDK_GUIDE.md](SDK_GUIDE.md)，集成方式见
[INTEGRATION.md](INTEGRATION.md)。

---

## 1. 约定

| 记号 | 含义 |
| --- | --- |
| `CPMEDIA_CAMERA_API` | 导出宏；使用方无需手动定义，包含头文件即可 |
| `noexcept` | 承诺不抛异常 |
| 阻塞 | 调用可能等待设备/子进程/采集线程，不建议在 GUI 线程长时间调用 |
| 回调线程 | 回调实际执行的线程 |

所有公共 API 均**不抛异常**。可失败的操作通过 `bool` 返回值和 `Error` 结构报告错误。

---

## 2. 头文件与模块

| 头文件 | 模块 | 依赖 |
| --- | --- | --- |
| `cpmedia/camera/types.h` | core | 标准库 |
| `cpmedia/camera/version.h` | core | 标准库 |
| `cpmedia/camera/log.h` | core | 标准库 |
| `cpmedia/camera/device_enumerator.h` | core | types |
| `cpmedia/camera/sensor_configurator.h` | core | types |
| `cpmedia/camera/frame.h` | core | 标准库 |
| `cpmedia/camera/video_source.h` | core | frame、types |
| `cpmedia/camera/camera_session.h` | core | frame、types |
| `cpmedia/camera/camera_grid_view.h` | widgets | Qt5 Widgets/OpenGL、frame、camera_session |
| `cpmedia/camera/qt_session_adapter.h` | widgets | Qt5 Core、camera_session |

所有 core 头文件都只包含标准库，不包含 Qt。

---

## 3. 版本与导出

### 3.1 版本宏（`version.h`）

```cpp
#define CPMEDIA_CAMERA_VERSION_MAJOR 1
#define CPMEDIA_CAMERA_VERSION_MINOR 0
#define CPMEDIA_CAMERA_VERSION_PATCH 0
#define CPMEDIA_CAMERA_VERSION_STRING "1.0.0"

namespace cpmedia::camera {
CPMEDIA_CAMERA_API const char *versionString() noexcept;
}
```

| 接口 | 返回 | 说明 |
| --- | --- | --- |
| `versionString()` | `"1.0.0"` | 运行时版本字符串，指针静态有效 |

### 3.2 导出宏（`export.h`）

```cpp
#define CPMEDIA_CAMERA_API          // 由构建系统设置可见性
#define CPMEDIA_CAMERA_HIDDEN       // 内部使用，不对外
```

### 3.3 共享库

| 库 | SONAME |
| --- | --- |
| core | `libcpmedia-camera-core.so.1` |
| widgets | `libcpmedia-camera-widgets.so.1` |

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
CPMEDIA_CAMERA_API const char *toString(ChannelState state) noexcept;
CPMEDIA_CAMERA_API const char *toString(ErrorCode code) noexcept;
```

返回静态字符串，如 `"Streaming"`、`"MediaCtlFailed"`。

---

## 5. 日志接口（`log.h`）

```cpp
enum class LogLevel { Debug, Info, Warning, Error };

using LogSink = std::function<void(LogLevel level, const std::string &message)>;

CPMEDIA_CAMERA_API void setLogSink(LogSink sink);
CPMEDIA_CAMERA_API void logMessage(LogLevel level, const std::string &message);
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
class CPMEDIA_CAMERA_API DeviceEnumerator {
public:
    static std::vector<DeviceInfo> enumerate();
};
```

| 接口 | 返回 | 说明 |
| --- | --- | --- |
| `enumerate()` | `std::vector<DeviceInfo>` | 扫描 `/dev/video*` 并解析所有 `/dev/media*` 拓扑 |

行为：

- 同步、阻塞；每个 media 节点执行一次 `media-ctl -d <node> -p`，超时 5 秒。
- `media-ctl` 不存在或失败时，仍然返回 video 节点，但 `captureEnabled == false`。
- 返回结果按 video 节点编号升序排列。

---

## 7. `SensorConfigurator`（`sensor_configurator.h`）

```cpp
class CPMEDIA_CAMERA_API SensorConfigurator {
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
- `apply()` 会跳过没有 sensor 信息的设备。
- 失败时 `error->message` 优先使用 `media-ctl` 的 stderr。

---

## 8. `Frame`（`frame.h`）

```cpp
class CPMEDIA_CAMERA_API Frame {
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
class CPMEDIA_CAMERA_API VideoSource {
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

## 10. `CameraSession`（`camera_session.h`）

### 10.1 类型

```cpp
using FrameCallback = std::function<void(int channel, Frame frame)>;
using StateCallback = std::function<void(int channel,
                                          ChannelState state,
                                          const Error &error)>;
```

- `channel == -1` 表示会话级错误。

### 10.2 `Config`

```cpp
struct Config {
    int channelCount = 8;
    std::vector<std::string> deviceOverride;
    int width = 1280;
    int height = 720;
    BufferMode bufferMode = BufferMode::Auto;
    int bufferCount = 4;
    bool configureSensorFormat = true;

    bool isValid() const noexcept;
};
```

| 字段 | 默认 | 说明 |
| --- | --- | --- |
| `channelCount` | 8 | 通道数，必须 > 0 |
| `deviceOverride` | 空 | 显式设备列表；空表示自动分配 |
| `width` / `height` | 1280×720 | 采集尺寸 |
| `bufferMode` | `Auto` | 缓冲模式 |
| `bufferCount` | 4 | 每通道缓冲数，>= 2 |
| `configureSensorFormat` | `true` | 是否调用 `media-ctl` 配置 sensor |

### 10.3 方法

```cpp
class CPMEDIA_CAMERA_API CameraSession {
public:
    CameraSession();
    ~CameraSession();

    CameraSession(const CameraSession &) = delete;
    CameraSession &operator=(const CameraSession &) = delete;

    void setConfig(const Config &config);
    Config config() const;

    void refreshDevices();
    std::vector<DeviceInfo> devices() const;

    bool start();
    void stop();
    bool isRunning() const;

    bool setResolution(int width, int height);

    int channelCount() const;
    int assignedChannelCount() const;
    std::string channelDevice(int channel) const;
    ChannelStats stats(int channel) const;
    int minFramesCaptured() const;

    void setFrameCallback(FrameCallback callback);
    void setStateCallback(StateCallback callback);
};
```

| 接口 | 返回 | 阻塞 | 说明 |
| --- | --- | --- | --- |
| `setConfig(config)` | 无 | 否 | 设置配置；建议停止时调用 |
| `config()` | 配置副本 | 否 | 读取当前配置 |
| `refreshDevices()` | 无 | 是 | 重新发现设备并重算通道分配；运行中不重算 |
| `devices()` | 设备列表 | 首次是 | 返回缓存；首次调用触发发现 |
| `start()` | 是否至少一路启动 | 是 | 配置 sensor 后启动所有已分配通道 |
| `stop()` | 无 | 是 | 停止所有通道并等待线程退出 |
| `isRunning()` | 会话是否处于启动状态 | 否 | `stop()` 前保持 true |
| `setResolution(w, h)` | 成功/失败 | 运行中是 | 运行中停止→重配 sensor→重启；停止时只更新配置 |
| `channelCount()` | 配置通道数 | 否 | — |
| `assignedChannelCount()` | 已分配设备数 | 否 | — |
| `channelDevice(ch)` | 节点路径 | 首次可能阻塞 | 无效通道返回空串 |
| `stats(ch)` | `ChannelStats` | 否 | 无效通道返回默认值 |
| `minFramesCaptured()` | 最小帧数 | 否 | 只统计已分配通道 |
| `setFrameCallback(cb)` | 无 | 否 | 单消费者；替换旧回调 |
| `setStateCallback(cb)` | 无 | 否 | 单消费者；替换旧回调 |

行为细节：

- `start()`：如果已经在运行，直接返回 `true`。
- 自动分配只使用 `DeviceInfo::isUsable()` 为 true 的节点，按节点编号升序。
- 显式 `deviceOverride` 按给定顺序分配；没有 sensor 信息的节点会跳过 sensor 配置。
- sensor 配置失败时整个 `start()` 返回 `false`，所有已分配通道状态置为 `Error`。
- 单个通道启动失败不会阻止其他通道启动；只要有一路成功，`start()` 返回 `true`。
- `stop()` 幂等；内部会先置 `running = false`，再逐个停止源。
- `setResolution()` 参数非法返回 `false`；尺寸未变化返回 `true`。
- `stats().frames` 包含未交付给消费者的帧；`dropped` 表示未交付数量。

线程约束：

- `start/stop/setResolution/setConfig/refreshDevices` 内部串行化，但禁止在回调中调用。
- 帧回调在对应通道的采集线程执行。
- 状态回调可能在采集线程或调用 `start/stop` 的线程执行。
- 回调中禁止再次调用 session 的接口（本实现不可重入）。

---

## 11. `CameraGridView`（`camera_grid_view.h`，widgets）

```cpp
class CPMEDIA_CAMERA_API CameraGridView : public QOpenGLWidget,
                                          protected QOpenGLFunctions {
    Q_OBJECT
public:
    explicit CameraGridView(QWidget *parent = nullptr);
    ~CameraGridView() override;

    void setSession(CameraSession *session);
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
| `setSession(session)` | 绑定 session；`nullptr` 表示解绑 |
| `setGrid(cols, rows)` | 设置网格；参数 `< 1` 时忽略 |
| `columns()` / `rows()` | 当前网格 |
| `channelCount()` | `columns * rows` |
| `clear()` | 丢弃待绘制帧并释放纹理/EGLImage |

约束：

- `setSession()` 会占用 session 唯一的 frame callback；不要同时安装其他消费者。
- session 必须比 widget 活得久，或先 `setSession(nullptr)`。
- `clear()` 应在 GUI 线程调用。
- 每个通道保留最新一帧；零拷贝模式下会占用一个驱动 buffer。
- `initializeGL()` / `paintGL()` 为 Qt 重写接口，使用方不要直接调用。

---

## 12. `QtSessionAdapter`（`qt_session_adapter.h`，widgets）

```cpp
class CPMEDIA_CAMERA_API QtSessionAdapter : public QObject {
    Q_OBJECT
public:
    explicit QtSessionAdapter(CameraSession *session, QObject *parent = nullptr);
    ~QtSessionAdapter() override;

signals:
    void channelStateChanged(int channel, int state, const QString &message);
};
```

| 成员 | 说明 |
| --- | --- |
| 构造函数 | 接管 `session` 的 state callback |
| `channelStateChanged` | `state` 为 `ChannelState` 的整数值；`channel == -1` 为会话级错误 |
| 析构函数 | 解除 callback 并拒绝后续投递 |

约束：

- 信号在 adapter 所属线程（通常是 GUI 线程）发出。
- 使用 adapter 后，不要再给同一 session 设置自定义 state callback（会覆盖）。
- adapter 可以带 QObject parent；也可以单独持有，但建议与 session 生命周期对齐。

---

## 13. 回调与线程安全

| 对象/操作 | 线程 |
| --- | --- |
| `VideoSource::FrameCallback` | 该 source 的采集线程 |
| `VideoSource::ErrorCallback` | 采集线程或调用 `start()` 的线程 |
| `CameraSession::FrameCallback` | 对应通道的采集线程 |
| `CameraSession::StateCallback` | 采集线程或调用 `start/stop/setResolution` 的线程 |
| `CameraGridView::paintGL` | Qt GUI 线程 |
| `QtSessionAdapter::channelStateChanged` | adapter 所属线程 |
| `start/stop/setResolution/setConfig/refreshDevices` | 任一单一线程，内部串行化 |

数据竞争说明：

- `Frame` 句柄可以跨线程拷贝/销毁；引用的图像数据只读。
- `CameraSession` / `VideoSource` 的查询接口（stats、状态、设备）内部加锁。
- 回调中不得调用会改变生命周期的接口。

---

## 14. 错误处理对照

| 场景 | 表现 |
| --- | --- |
| 配置非法 | `start()` 返回 `false`；状态回调 `channel=-1, Error` |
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
| `CameraSession::Config` | `channelCount` | 8 |
| `CameraSession::Config` | `width × height` | 1280×720 |
| `CameraSession::Config` | `bufferMode` | `Auto` |
| `CameraSession::Config` | `bufferCount` | 4 |
| `CameraSession::Config` | `configureSensorFormat` | `true` |
| `CameraGridView` | 网格 | 4×2 |

---

## 16. ABI 与兼容性

- 公共类使用 PIMPL，隐藏实现符号；仅 `CPMEDIA_CAMERA_API` 导出。
- 增加方法/字段通常保持源码兼容；删除或修改签名不兼容。
- core 使用 C++17 标准库类型，跨编译器/标准库版本不保证二进制兼容。
- widgets 的 ABI 与 Qt 5.15 绑定。
- 当前不提供稳定 C ABI；如需跨语言调用，需要额外的 C/JNI 包装层。
- `find_package(CpMediaCamera 1.0)` 使用 `SameMajorVersion` 兼容策略。

---

## 17. 公共符号索引

### core

```text
cpmedia::camera::versionString
cpmedia::camera::toString(ChannelState)
cpmedia::camera::toString(ErrorCode)
cpmedia::camera::setLogSink
cpmedia::camera::logMessage
cpmedia::camera::DeviceEnumerator::enumerate
cpmedia::camera::SensorConfigurator::buildCommand/execute/apply
cpmedia::camera::Frame::{isValid,width,height,stride,data,dmaBufFd,
                         isZeroCopy,streamGeneration,bufferIndex,release}
cpmedia::camera::VideoSource::{start,stop,isRunning,width,height,
                               isZeroCopy,streamGeneration,stats,
                               setFrameCallback,setErrorCallback}
cpmedia::camera::CameraSession::{setConfig,config,refreshDevices,devices,
                                 start,stop,isRunning,setResolution,
                                 channelCount,assignedChannelCount,
                                 channelDevice,stats,minFramesCaptured,
                                 setFrameCallback,setStateCallback}
```

### widgets

```text
cpmedia::camera::CameraGridView::{setSession,setGrid,columns,rows,
                                  channelCount,clear}
cpmedia::camera::QtSessionAdapter::channelStateChanged
```
