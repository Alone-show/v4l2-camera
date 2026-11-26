# CPMedia Camera SDK

Linux 多通道 V4L2 相机采集 C++17 SDK（aarch64 / x86_64）。

从多个 `/dev/video*` 节点采集 `NV12` 帧，通过 media controller 拓扑解析上游 sensor，
使用 `media-ctl` 配置 sensor 格式，并支持通过 `dma-buf` / `EGLImage` 实现 GPU 零拷贝。

SDK 分为两个库：

| 库 | 依赖 | 内容 |
| --- | --- | --- |
| `cpmedia-camera-core` | 仅 libc / libstdc++ / pthread | 设备发现、sensor 格式、`VideoSource`、`CameraSession`、`Frame` |
| `cpmedia-camera-widgets`（可选） | Qt 5 Widgets/OpenGL + core | `CameraGridView` 预览控件、`QtSessionAdapter` |

core 库的公共头文件和链接接口中**不包含任何 Qt 依赖**，因此可以被非 Qt 服务和工具直接使用。

## 目录结构

```
include/cpmedia/camera/   公共头文件
src/core/                 无 Qt 的 core 实现
src/widgets/              Qt OpenGL 预览控件
examples/preview-app/     交互式 8 路预览（CPMediaCameraPreview）
examples/headless-capture/ 无界面自测 / 帧计数工具
examples/minimal-core/    最小的 core 使用示例
tests/                    单元测试和安装树消费者烟测
cmake/                    package config、Qt5 qmake-query 适配、交叉工具链
packaging/                pkg-config 和 qmake 集成模板
archive/                  已退役的 Android / vendor 资产（不参与构建）
```

## 环境要求

- Linux，提供 V4L2（`<linux/videodev2.h>`）和 C++17 编译器。
- `media-ctl` 在 `PATH` 中，用于拓扑发现和 sensor 格式配置。
- `media-ctl -V` 通常需要 root 权限，除非 media 节点对应用用户可写。
- 仅当启用预览控件时需要 Qt 5.15（Widgets + OpenGL）。

设备发现只保留“存在使能上游链路”的采集节点，因此会自动过滤
`rkcif_tools_id*`、`rkcif-mipi-luma` 等辅助节点。解析会沿 media graph 穿过
CSI-2 / D-PHY 等中间实体，直到找到上游 `Sensor`；同时兼容
`nvp6158`、`rn6864m` 等 vendor 解码器/传感器名称。

## 构建与安装

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"
ctest --test-dir build --output-on-failure
cmake --install build --prefix /opt/cpmedia-camera
```

常用选项：

| 选项 | 默认值 | 说明 |
| --- | --- | --- |
| `CPMEDIA_BUILD_WIDGETS` | `ON` | 构建 `cpmedia-camera-widgets` 和预览程序 |
| `CPMEDIA_BUILD_EXAMPLES` | `ON` | 构建 `CPMediaCameraPreview`、`cpmedia-headless-capture`、`cpmedia-minimal-core` |
| `CPMEDIA_BUILD_TESTS` | `ON` | 构建单元测试（交叉编译时自动禁用） |
| `BUILD_SHARED_LIBS` | `ON` | 构建共享库，SONAME 为 `libcpmedia-camera-*.so.1` |

### 交叉编译（cpdevice aarch64）

```sh
cmake -S . -B build-aarch64 \
      -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/cpdevice-aarch64.cmake \
      -DCMAKE_BUILD_TYPE=Release
cmake --build build-aarch64 -j"$(nproc)"
```

目标 sysroot 中的 Qt 只有 qmake 安装（没有 `Qt5Config.cmake`），因此
`cmake/FindCpMediaQt5.cmake` 会通过 `qmake -query` 生成 imported targets。
工具链文件将 `CPMEDIA_QMAKE_HINT` 指向交叉 Qt 的 `qmake`（该文件是 host 可执行文件）。

## 快速开始（仅 core）

```cpp
#include <cpmedia/camera/camera_session.h>

cpmedia::camera::CameraSession session;

cpmedia::camera::CameraSession::Config config;
config.channelCount = 8;
config.width = 1920;
config.height = 1080;
config.bufferMode = cpmedia::camera::BufferMode::Auto;
session.setConfig(config);

session.setFrameCallback([](int channel, cpmedia::camera::Frame frame) {
    if (frame.isZeroCopy()) {
        // 在渲染线程中将 frame.dmaBufFd() 导入为 EGLImage
    } else {
        // frame.data()：紧凑排列的 NV12，stride == width
    }
    // 最后一个 Frame 句柄释放时，驱动 buffer 自动归还
});

session.setStateCallback([](int channel, cpmedia::camera::ChannelState state,
                            const cpmedia::camera::Error &error) {
    if (state == cpmedia::camera::ChannelState::Error) {
        // channel == -1 表示会话级错误
    }
});

session.start();
// ...
session.stop();
```

### 预览控件

```cpp
#include <cpmedia/camera/camera_grid_view.h>
#include <cpmedia/camera/camera_session.h>

CameraSession session;
CameraGridView *view = new CameraGridView(parent);
view->setGrid(4, 2);
view->setSession(&session);
```

`CameraGridView::setSession()` 会占用 session 唯一的 frame callback。
控件挂载期间不要再设置其他 frame callback；销毁任一方之前先调用
`view->setSession(nullptr)`。

## 线程与帧生命周期

- `start()` / `stop()` / `setResolution()` / `setConfig()` / `refreshDevices()`
  内部串行化，禁止在回调中调用。
- 帧回调在对应通道的采集线程执行；状态回调在采集线程或调用
  `start()` / `stop()` 的线程执行。
- `Frame` 是可拷贝的引用计数句柄。拷贝模式持有紧凑 NV12 数据
  （`data()`，`stride() == width()`）；零拷贝模式持有驱动 buffer，
  通过 `dmaBufFd()` 暴露。
- 当最后一个 `Frame` 句柄析构或调用 `release()` 时，驱动 buffer / 拷贝数据被释放。
  只要还有空闲 buffer，消费者可以保留最新一帧（预览控件就是这样做的）而不会阻塞采集。
- 零拷贝帧必须在与采集设备共享 EGL display 的 GL 上下文中导入；
  否则请使用 `BufferMode::Copy`。
- 调用 `stop()` 前应释放零拷贝帧（以及预览控件的缓存帧）：
  dma-buf fd 属于采集源，会随 source 一起关闭。拷贝模式的数据在句柄存活期间始终有效。
- API 不抛异常；失败通过返回值和 `Error` 回调传递。

## 示例程序

```sh
# 交互式 8 路网格（Start/Stop、720p/1080p）
./build/CPMediaCameraPreview

# 无界面自测：所有通道达到 --frames 时退出 0，超时退出 2
./build/CPMediaCameraPreview --autostart --frames 30
./build/CPMediaCameraPreview --resolution 1080 --autostart --frames 30
./build/CPMediaCameraPreview --devices /dev/video0,/dev/video1 --autostart --frames 30

# 无 Qt 的 headless 工具，参数相同
./build/cpmedia-headless-capture --resolution 1080 --frames 30

# 最小示例：设备发现 + 单路采集
./build/cpmedia-minimal-core
```

`CPMediaCameraPreview` 保留原有 CLI、输出行（`TEST_START`、`TEST_OK`、
`TEST_TIMEOUT`）和退出码（`0` 成功、`2` 超时、`1` 参数错误）。

### Rockchip Android 板卡

**打包预览 APK（Qt 5.15.2 Android Kit，JDK 11，Android SDK Platform 31）：**
在 Qt Creator 重新运行 CMake 后，将 CMake 构建目标选为
`CPMediaCameraPreview_apk`。这个目标会完成编译和打包，不依赖 Qt Creator 的
“构建安卓 APK”步骤。如果该步骤仍报 `Product type is not an application`，
可以关闭它，直接构建以下目标：

```sh
cmake --build build/Qt_5_15_2_for_Android_Multi_Abi-Debug --target CPMediaCameraPreview_apk
```

产物位于对应构建目录的 `preview-apk/CPMediaCameraPreview-debug.apk`；
每次打包使用当前 Kit 配置的 `ANDROID_ABI`。

在提供 `/system/xbin/su` 且允许应用调用它的 SPRING2_MIX 调试固件上，
可在 Qt Creator 的 CMake 配置中设置 `CPMEDIA_ANDROID_DEBUG_MEDIA_CTL_SU=ON`。
此选项默认关闭，仅在 Android Debug 构建生效。它只用固件现有的 `su` 运行
`media-ctl`，不会修改设备节点权限，也不会让 APK 的主进程以 root 运行。
发布版本应通过固件提供的摄像头服务访问受限节点。

Android 构建的 V4L2 core 使用设备上的 `/vendor/bin/media-ctl` 发现拓扑和配置
上游 pad，沿用拓扑报告的格式名（SPRING2_MIX 上为 `UYVY2X8`），不附加
`field:none`。Linux 仍使用 PATH 中的 `media-ctl` 和原有语法。

可以用 Android NDK 构建板上自测程序（将 `ANDROID_NDK_HOME` 指向 NDK 根目录）：

```sh
cmake -S . -B build/android-arm64 \
  -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-21 -DANDROID_STL=c++_static \
  -DCPMEDIA_BUILD_WIDGETS=OFF -DBUILD_SHARED_LIBS=OFF
cmake --build build/android-arm64 --target cpmedia-headless-capture
adb push build/android-arm64/cpmedia-headless-capture /data/local/tmp/
adb shell 'chmod 755 /data/local/tmp/cpmedia-headless-capture'
adb shell '/data/local/tmp/cpmedia-headless-capture --resolution 720 --frames 30'
```

在 SPRING2_MIX 上，720p 八路均可出帧；1080p 预期只有 `/dev/video0`–`3`
和 `/dev/video5`–`6` 出帧。自测要求所有选定通道都达到帧数，验证 1080p
时应显式选择这六路：

```sh
adb shell '/data/local/tmp/cpmedia-headless-capture --resolution 1080 --frames 30 --devices /dev/video0,/dev/video1,/dev/video2,/dev/video3,/dev/video5,/dev/video6'
```

运行进程需要访问 `/dev/media*`、`/dev/v4l-subdev*` 和 `/dev/video*`，
并能执行 vendor 工具。测试前请关闭其他占用摄像头的应用；普通 APK 的
`CAMERA` 权限不等同于直接访问这些节点的权限。

## 集成到其他工程

完整的开发者手册和 API 参考见 [docs/SDK_GUIDE.md](docs/SDK_GUIDE.md)；
逐接口的签名、参数、返回值和线程约束见
[docs/API_REFERENCE.md](docs/API_REFERENCE.md)；
CMake、pkg-config 和 qmake 集成方式（含可选的 Qt widgets 组件）见
[docs/INTEGRATION.md](docs/INTEGRATION.md)。

改造思路、实施过程和验证记录见
[docs/REFACTORING_REPORT.md](docs/REFACTORING_REPORT.md)。

## 说明与限制

- 采集后端为 V4L2。Android 适配针对提供 vendor `media-ctl` 的板卡，不包括
  Camera2 或通用 APK 适配；旧的 Android / vendor 资产仍保留在 `archive/`。
- 采集要求多平面流式接口（`V4L2_CAP_VIDEO_CAPTURE_MPLANE`）和单平面 NV12，
  与 Rockchip `rkcif` 节点的行为一致。
- `media-ctl` 以外部进程方式调用。如果流水线已由其他组件配置，可设置
  `CameraSession::Config::configureSensorFormat = false`。
- 固定的 8 通道 / 4×2 布局已移除：session 通道数和控件网格
  （`setGrid(columns, rows)`）均可配置。

## 版本

SDK 版本 `1.0.0`（`include/cpmedia/camera/version.h`，SONAME `.so.1`）。
预览程序保留自己的 `2.0.0` 应用版本号。
