# v4l-cam SDK

Linux 多通道 V4L2 相机采集 C++17 SDK（aarch64 / x86_64）。

从多个 `/dev/video*` 节点采集 `NV12` 帧，通过 media controller 拓扑解析上游 sensor，
使用 `media-ctl` 配置 sensor 格式，并支持通过 `dma-buf` / `EGLImage` 实现 GPU 零拷贝。

SDK 分为两个库：

| 库 | 依赖 | 内容 |
| --- | --- | --- |
| `v4l-cam-core` | 仅 libc / libstdc++ / pthread | 设备发现、sensor 格式、`CameraManager`、`VideoSource`、`Frame` |
| `v4l-cam-widgets`（可选） | Qt 5 Widgets/OpenGL + core | `CameraGridView` 预览控件 |

core 库的公共头文件和链接接口中**不包含任何 Qt 依赖**，因此可以被非 Qt 服务和工具直接使用。

## 目录结构

```
include/v4l/camera/          公共头文件
src/core/                   无 Qt 的 core 实现
src/widgets/                Qt OpenGL 预览控件
examples/preview-app/       交互式 8 路预览（V4lCamPreview）
examples/headless-capture/  无界面自测 / 帧计数工具
examples/minimal-core/      最小的 core 使用示例
tests/                      单元测试和安装树消费者烟测
cmake/                      package config、Qt5 qmake-query 适配、交叉工具链
packaging/                  pkg-config 和 qmake 集成模板
archive/                    已退役的 Android / vendor 资产（不参与构建）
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
cmake --install build --prefix /opt/v4l-cam
```

常用选项：

| 选项 | 默认值 | 说明 |
| --- | --- | --- |
| `V4L_CAM_BUILD_WIDGETS` | `ON` | 构建 `v4l-cam-widgets` 和预览程序 |
| `V4L_CAM_BUILD_EXAMPLES` | `ON` | 构建 `V4lCamPreview`、`v4l-cam-headless-capture`、`v4l-cam-minimal-core` |
| `V4L_CAM_BUILD_TESTS` | `ON` | 构建单元测试（交叉编译时自动禁用） |
| `BUILD_SHARED_LIBS` | `ON` | 构建共享库，SONAME 为 `libv4l-cam-*.so.2` |

### 交叉编译（cpdevice aarch64）

```sh
cmake -S . -B build-aarch64 \
      -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/cpdevice-aarch64.cmake \
      -DCMAKE_BUILD_TYPE=Release
cmake --build build-aarch64 -j"$(nproc)"
```

目标 sysroot 中的 Qt 只有 qmake 安装（没有 `Qt5Config.cmake`），因此
`cmake/FindV4lCamQt5.cmake` 会通过 `qmake -query` 生成 imported targets。
工具链文件将 `V4L_CAM_QMAKE_HINT` 指向交叉 Qt 的 `qmake`（该文件是 host 可执行文件）。

## 快速开始（仅 core）

```cpp
#include <v4l/camera/camera_manager.h>

using namespace v4l::camera;

CameraManager camera(7); // 从 0 开始：第 8 个可用采集节点
CameraManager::Config config;
config.capture.width = 1920;
config.capture.height = 1080;

camera.setFrameCallback([](Frame frame) {
    if (frame.isZeroCopy()) {
        // 在渲染线程中将 frame.dmaBufFd() 导入为 EGLImage
    } else {
        // frame.data()：紧凑排列的 NV12，stride == width
    }
    // 最后一个 Frame 句柄释放时，驱动 buffer 自动归还
});

camera.setErrorCallback([](const Error &error) {
    // 记录 error.message。
});

if (camera.start(config)) {
    // 应用运行期间仅此设备采集。
    camera.stop();
}
```

`CameraManager::devices()` 列出索引与 `/dev/videoN` 的映射；索引不等于设备编号。
创建多路实例时，可将同一份列表传给 `CameraManager(index, devices)`，每路独立启停。
2.0 用此接口替换了 `CameraSession`；使用旧接口的应用需要重新编译并迁移。

### 预览控件

```cpp
#include <v4l/camera/camera_grid_view.h>

auto *view = new v4l::camera::CameraGridView(parent);
view->setGrid(4, 2);
camera.setFrameCallback([view](v4l::camera::Frame frame) {
    view->submitFrame(7, frame); // 第 8 格；与采集设备索引可独立设置
});
```

完整预览示例见 [`examples/preview-app`](examples/preview-app)：停止时先同步停止向控件提交帧，
再在 GUI 线程调用 `view->clear()` 释放缓存帧，最后停止采集。

## 线程与帧生命周期

- `start()` / `stop()` 在单个实例内串行化，禁止在回调中调用。
- 帧回调在对应相机的采集线程执行；错误回调也可能在调用 `start()` 的线程执行。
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
./build/V4lCamPreview

# 无界面自测：所有通道达到 --frames 时退出 0，超时退出 2
./build/V4lCamPreview --autostart --frames 30
./build/V4lCamPreview --resolution 1080 --autostart --frames 30
./build/V4lCamPreview --devices /dev/video0,/dev/video1 --autostart --frames 30

# 无 Qt 的 headless 工具，参数相同
./build/v4l-cam-headless-capture --resolution 1080 --frames 30

# 最小示例：设备发现 + 按索引单路采集（默认 0）
./build/v4l-cam-minimal-core
./build/v4l-cam-minimal-core 7
```

`V4lCamPreview` 保留原有 CLI、输出行（`TEST_START`、`TEST_OK`、
`TEST_TIMEOUT`）和退出码（`0` 成功、`2` 超时、`1` 参数错误）。

### Rockchip Android 板卡

**打包预览 APK（Qt 5.15.2 Android Kit，JDK 11，Android SDK Platform 31）：**
CMake 会为 Qt 5.15 生成 `android_deployment_settings.json`，并把路径导出给
Qt Creator；同时把 `v4l-cam-core`/`v4l-cam-widgets` 输出到
`android-build/libs/<abi>`。在 Qt Creator 中选中 `V4lCamPreview` run
configuration 后直接 Build，内置的“Build Android APK”步骤即可生成 APK。
APK 步骤里的 “Android build platform SDK” 需选择 `android-31`。

产物位于对应构建目录：

```sh
build/<Kit 构建目录>/android-build/build/outputs/apk/debug/android-build-debug.apk
```

也可以不经过 Qt Creator 的 APK 步骤，直接构建标准 `apk` target 或项目自带的
`V4lCamPreview_apk` target：

```sh
cmake --build build/Qt_5_15_2_for_Android_Multi_Abi-Debug --target apk
cmake --build build/Qt_5_15_2_for_Android_Multi_Abi-Debug --target V4lCamPreview_apk
```

`apk` 的产物在 `<build>/android-build/build/outputs/apk/debug/`；
`V4lCamPreview_apk` 的产物在 `<build>/preview-apk/V4lCamPreview-debug.apk`。
两者都使用当前 Kit 配置的 `ANDROID_ABI`。

如果 Qt Creator 仍报 `Product type is not an application`，先确认重新 Configure
后 `CMakeCache.txt` 里有 `ANDROID_DEPLOYMENT_SETTINGS_FILE`，并且 run
configuration 选的是 `V4lCamPreview`；也可以用上面的 `V4lCamPreview_apk`
target 绕过 Qt Creator 的 APK 步骤。

Android 构建固定使用固件提供的 `/system/xbin/su` 运行 `/vendor/bin/media-ctl`
（即 `su 0 media-ctl ...`），Debug/Release 均如此，不再需要 CMake 开关。
前提是固件存在该 `su` 且允许本应用调用；它只用固件现有的 `su` 运行
`media-ctl`，不会修改设备节点权限，也不会让 APK 的主进程以 root 运行。
若板卡没有可用的 `su`，需要自行预配置流水线并将 `configureSensorFormat`
设为 `false`，或修改 `src/core/media_ctl_platform.h` 去掉 `su` 包装。

Android 构建的 V4L2 core 使用设备上的 `/vendor/bin/media-ctl` 发现拓扑和配置
上游 pad，沿用拓扑报告的格式名（SPRING2_MIX 上为 `UYVY2X8`），不附加
`field:none`。Linux 仍使用 PATH 中的 `media-ctl` 和原有语法。

可以用 Android NDK 构建板上自测程序（将 `ANDROID_NDK_HOME` 指向 NDK 根目录）：

```sh
cmake -S . -B build/android-arm64 \
  -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-21 -DANDROID_STL=c++_static \
  -DV4L_CAM_BUILD_WIDGETS=OFF -DBUILD_SHARED_LIBS=OFF
cmake --build build/android-arm64 --target v4l-cam-headless-capture
adb push build/android-arm64/v4l-cam-headless-capture /data/local/tmp/
adb shell 'chmod 755 /data/local/tmp/v4l-cam-headless-capture'
adb shell '/data/local/tmp/v4l-cam-headless-capture --resolution 720 --frames 30'
```

在 SPRING2_MIX 上，720p 八路均可出帧；1080p 预期只有 `/dev/video0`–`3`
和 `/dev/video5`–`6` 出帧。自测要求所有选定通道都达到帧数，验证 1080p
时应显式选择这六路：

```sh
adb shell '/data/local/tmp/v4l-cam-headless-capture --resolution 1080 --frames 30 --devices /dev/video0,/dev/video1,/dev/video2,/dev/video3,/dev/video5,/dev/video6'
```

多路一起启动时，示例先用 `SensorConfigurator::apply()` 配置全部选定端口，再给各路
`CameraManager::start()` 传入 `configureSensorFormat = false`。板卡上的部分解码器在任一路开流后会拒绝配置其他端口。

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
  `CameraManager::Config::configureSensorFormat = false`。
- 固定的 8 通道 / 4×2 布局已移除：session 通道数和控件网格
  （`setGrid(columns, rows)`）均可配置。

## 版本

SDK 版本 `2.0.0`（`include/v4l/camera/version.h`，SONAME `.so.2`）。
预览程序保留自己的 `2.0.0` 应用版本号。
