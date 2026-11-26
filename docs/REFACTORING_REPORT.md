# CPMedia Camera SDK 化改造报告

- 工程：`CameraPreview_opengl_android_linux_v4l`
- 日期：2026-10-20
- SDK 版本：1.0.0
- 范围：Linux V4L2，aarch64 / x86_64
- 目标：把单体 Qt 预览应用改造成可交付、可复用、可分发的 C++ SDK

---

## 1. 背景与目标

改造前，工程是一个 `TEMPLATE = app` 的 qmake 单体程序：设备发现、`media-ctl` 配置、
V4L2 抓流、dma-buf 零拷贝、OpenGL 渲染、8 路编排、CLI 自测全部在一个可执行目标里。
代码能跑，但无法作为 SDK 被其他工程复用，也无法独立测试和发布。

改造目标：

1. 明确公共 API 与实现边界，其他工程可以 `find_package` / qmake 引入。
2. 核心抓流能力不依赖 Qt，可被无界面服务、命令行工具直接使用。
3. 预览控件独立成可选模块，只负责渲染。
4. 保留原有行为：`CPMediaCameraPreview` 的 CLI、`TEST_*` 输出、退出码 0/1/2 不变。
5. 保持既有交叉工具链（cpdevice aarch64 / Qt 5.15.2）可构建。
6. 建立单元测试、安装树消费者测试和真机验证闭环。

---

## 2. 改造前诊断

| 维度 | 问题 |
| --- | --- |
| 依赖耦合 | 抓流、渲染、设备发现、业务编排、CLI 在同一个 app 目标内 |
| 公共 API | 直接暴露 `V4l2Capture`、`QString`、`std::function`，没有导出宏和版本号 |
| 业务位置 | 通道分配、sensor 去重、分辨率重启在 `MainWindow` 里，UI 与业务无法分离 |
| 硬编码 | 8 通道 / 4×2 网格写死在 `CameraGridView` |
| 资源管理 | dma-buf 通过 `queueBuffer(index)` 手工归还，调用方容易漏还或重复还 |
| 构建交付 | 只有 `.pro`，无 install/export、无 pkg-config、无 qmake 集成文件 |
| 测试 | 无单元测试，只能上设备跑 UI 或 headless |
| 仓库卫生 | `build/` 有 1252 个文件被 git 跟踪；无 `.gitignore` |
| 遗留资产 | `android/`、`third_party/cpmedia`、`third_party/cpbase` 已废弃但仍参与工程视图 |

改造前源码共 14 个文件（不含 Qt 生成物），全部在仓库根目录或 `cli/`。

---

## 3. 改造思路

### 3.1 先定 API 边界，再搬代码

SDK 化的第一步不是移动文件，而是从“使用方视角”写公共头文件：

- 使用方需要什么：发现设备、配置分辨率、启动/停止、拿帧、拿状态。
- 使用方不该看到什么：ioctl、`media-ctl` 命令行、线程、EGL、Qt 类型。
- 因此先设计 `DeviceInfo` / `CaptureConfig` / `Frame` / `VideoSource` /
  `CameraSession` / `CameraGridView`，再把旧实现搬进这些接口后面。

这样避免了“把旧类原样加个导出宏”的伪 SDK 化。

### 3.2 依赖方向单向化

```text
cpmedia-camera-widgets  ──►  cpmedia-camera-core
        │                          ▲
        │                          │
        └────────► examples ◄──────┘
```

- core 不依赖 Qt Widgets/OpenGL，也不依赖 QtCore。
- widgets 依赖 core 和 Qt5 Widgets/OpenGL。
- examples 只依赖公共 API，不包含内部实现。

依赖方向固定后，core 可以被任意 C++17 工程链接，widgets 可以被 Qt 工程链接。

### 3.3 用生命周期模型替代 UI 记账

旧实现中，零拷贝帧的归还依赖调用方记住 `queueBuffer(index)`；`CameraGridView`
还通过 `autoRecycle` 区分渲染/无渲染模式。

新模型把“帧”设计成引用计数句柄 `Frame`：

- 回调交出 `Frame`，最后一个句柄析构时自动归还 dma-buf 或释放拷贝。
- 消费端可以跨线程转发、缓存最新一帧（预览控件就是这么做的）。
- 回调不存在时，采集线程立即归还并计数，不再需要 `autoRecycle` 开关。

### 3.4 编排上移

把 `MainWindow` 里的业务逻辑抽成 `CameraSession`：

- 设备发现与通道自动分配
- `media-ctl` sensor 格式配置与 `(media, entity, pad)` 去重
- 分辨率切换时的停止/重配/重启
- 每通道状态与统计

UI 只保留按钮、标题、状态栏和网格布局，不再持有业务状态。

### 3.5 行为等价优先

改造过程中始终以“旧程序行为”为基准：

- 命令行参数、帮助文本、输出行、退出码不变。
- 自动分配只选“有使能上游链路”的节点。
- `BufferMode::Auto` 仍然先尝试 dma-buf，失败回退 CPU 拷贝。
- 传感器格式仍使用 `UYVY8_2X8` 默认值并支持 vendor sensor 名称识别。

### 3.6 可验证性设计

- `media-ctl -p` 解析做成纯函数，用真实拓扑文本做 fixture 单测。
- sensor 命令构造与去重逻辑独立成 `SensorConfigurator`，可单测。
- `Frame` 引用计数用内部工厂测试，不依赖硬件。
- 公共头文件单独编译，保证 core 不偷偷引入 Qt。
- 安装后用 CMake / qmake 消费者工程做烟测。
- 真机测试用旧版程序做 A/B 对照，区分“回归”和“设备限制”。

### 3.7 构建系统务实选择

- CMake 作为主构建：install/export、SONAME、pkg-config、消费者 `find_package` 都依赖它。
- 交叉 sysroot 里的 Qt5 没有 CMake 包，因此实现
  `FindCpMediaQt5.cmake`，通过 `qmake -query` 生成 imported targets。
- 同时产出 `.pri`，保留 qmake 使用方的接入方式。
- 新增 `cpdevice-aarch64.cmake`，把交叉编译器、sysroot、qmake hint 固化下来。

### 3.8 增量迁移，每一步可编译

按 P0 → P6 推进，每一步都保持构建通过：

1. 仓库清理
2. 构建骨架
3. 设备发现
4. sensor + 抓流
5. Session 编排
6. widgets + 示例 + 交付
7. 测试 / 安装 / 文档

---

## 4. 目标架构

### 4.1 目录

```text
include/cpmedia/camera/
  export.h  version.h  types.h  log.h
  device_enumerator.h  sensor_configurator.h
  frame.h  video_source.h  camera_session.h
  camera_grid_view.h  qt_session_adapter.h

src/core/       无 Qt
src/widgets/    Qt5 Widgets + OpenGL
examples/       preview-app / headless-capture / minimal-core
tests/          单测 + 安装树消费者
cmake/          package config / Qt5 qmake-query / toolchain
packaging/      pkg-config / qmake pri
docs/           集成文档 + 历史优化文档
archive/        退役的 Android / vendor 资产
```

### 4.2 两个库

| 库 | 依赖 | 内容 |
| --- | --- | --- |
| `cpmedia-camera-core` | libc / libstdc++ / pthread / libm / libgcc | 设备发现、sensor 配置、抓流、Session、Frame |
| `cpmedia-camera-widgets` | core + Qt5 Widgets/OpenGL + EGL/GLESv2 | `CameraGridView`、`QtSessionAdapter` |

交叉产物实测依赖：

```text
core:    libpthread libstdc++ libm libgcc_s libc
widgets: core libQt5Widgets libQt5OpenGL libEGL libGLESv2 libQt5Gui libQt5Core ...
```

core 的导出符号中 Qt 符号数量为 **0**。

### 4.3 公共 API 职责

| 类型 | 职责 |
| --- | --- |
| `DeviceInfo` | video/media 节点、sensor entity/pad、mbus 格式、能力标记 |
| `DeviceEnumerator` | 扫描 `/dev` 并解析 `media-ctl -p` 拓扑 |
| `SensorConfigurator` | 生成/执行 `media-ctl -V` 命令，按 sensor pad 去重 |
| `VideoSource` | 单节点抓流、回调、零拷贝/拷贝模式、统计 |
| `Frame` | 引用计数帧句柄，跨线程安全，自动归还 buffer |
| `CameraSession` | 多通道发现、分配、格式配置、启停、分辨率切换、状态 |
| `CameraGridView` | 只渲染，网格尺寸可配置 |
| `QtSessionAdapter` | 采集线程回调 → Qt 主线程信号 |

### 4.4 线程与生命周期契约

- `start/stop/setResolution/setConfig/refreshDevices` 内部串行化，禁止在回调中调用。
- 帧回调在对应通道的采集线程执行；状态回调在采集线程或调用 `start/stop` 的线程执行。
- `Frame` 可拷贝，最后一个句柄析构才归还。
- 零拷贝 `Frame` 不得跨 `stop()` 持有（fd 随 source 关闭）；拷贝模式的数据随句柄存活。
- API 不抛异常，失败通过返回值和 `Error` 回调传递。
- 公共类全部 PIMPL，默认隐藏符号，仅 `CPMEDIA_CAMERA_API` 导出。

---

## 5. 关键设计决策

| 决策 | 备选方案 | 选择原因 | 代价 |
| --- | --- | --- | --- |
| core 纯 std、无 Qt | 头文件无 Qt、内部用 QtCore | 真正可被非 Qt 工程链接；依赖面最小 | 重写进程调用、目录扫描、正则 |
| `Frame` 引用计数 | 保留 `queueBuffer(index)` | 消除漏还/重复还；支持跨线程缓存 | 每帧多一次 shared_ptr 操作 |
| 编排放入 `CameraSession` | UI 继续编排 | 无 UI 场景可复用；逻辑可测 | Session 状态机复杂度上升 |
| 单一 frame callback | 多监听者 | API 简单，先满足预览/headless | 应用与 widget 不能同时消费 |
| widgets 独立库 | 单库包含 UI | 后台程序不必部署 QtWidgets/OpenGL | 多一个构建目标 |
| CMake 为主 + `.pri` | 仅 qmake / 仅 CMake | 兼顾标准交付与现有工作流 | 两套集成文件需同步 |
| qmake-query 适配 Qt5 | 给 sysroot 补 Qt5 CMake 包 | 不改动厂商 sysroot | 依赖 host qmake/moc 可执行 |
| 保留 8 路默认值 | 完全去掉默认值 | 不改变示例行为 | 默认值仍存在于示例层 |
| CLI 完全兼容 | 重新设计 CLI | 设备脚本和产线自测不用改 | 新能力只能通过 SDK API 使用 |

---

## 6. 实施内容

### P0 仓库清理

- `git rm --cached build/`：移除 1252 个构建产物跟踪。
- 新增 `.gitignore`。
- `android/`、`third_party/cpmedia`、`third_party/cpbase` 移入 `archive/`。
  保留文件以备追溯，但不再参与构建。

### P1 构建骨架

- 新增 `CMakeLists.txt`、`export.h`、`version.h`。
- 选项：`CPMEDIA_BUILD_WIDGETS` / `EXAMPLES` / `TESTS` / `BUILD_SHARED_LIBS`。
- 共享库带 `VERSION 1.0.0` / `SOVERSION 1`。
- 新增交叉 toolchain 和 Qt5 qmake-query 模块。

### P2 设备发现

- `v4l2device.cpp` 拆为 `DeviceEnumerator` + `media_topology_parser`。
- `QDir` → `std::filesystem`。
- `QProcess` → `fork/execvp + pipe + poll`，带超时与 stderr 捕获。
- 拓扑解析改为 `std::regex`，保留 vendor sensor 名称兼容。
- 真实拓扑 fixture 单测覆盖：单 sensor、中间 D-PHY、无链路节点、空输入。

### P3 sensor + 抓流

- `SensorFormatConfigurer` → `SensorConfigurator`，命令构造与执行分离。
- `V4l2Capture` → `VideoSource` + `Frame`。
- 支持 `Auto / ZeroCopy / Copy`，保留 expbuf 失败回退。
- 拷贝模式总是输出 packed NV12（`stride == width`），避免行对齐问题泄漏给消费者。

### P4 Session 编排

- 新增 `CameraSession`。
- 通道自动分配/显式覆盖、sensor 去重、分辨率重启、状态与统计。
- `configureSensorFormat=false` 允许跳过 `media-ctl`。

### P5 widgets

- `CameraGridView` 剥离抓流，仅渲染。
- 网格可配置；EGLImage 缓存按 `(bufferIndex, generation, fd)` 失效。
- 新增 `QtSessionAdapter`，跨线程回调转 Qt 信号。
- `MainWindow` 退化为示例壳。

### P6 测试、交付与文档

- 4 个单元测试 + 安装树消费者测试（CMake core/widgets、qmake core/widgets）。
- install/export、pkg-config、`.pri`。
- `README.md` 重写，新增 `docs/INTEGRATION.md`、`CHANGELOG.md`。

---

## 7. 文件映射

| 改造前 | 改造后 |
| --- | --- |
| `v4l2device.{h,cpp}` | `src/core/device_enumerator.cpp` + `media_topology_parser.{h,cpp}` |
| `sensorformatconfigurer.{h,cpp}` | `src/core/sensor_configurator.cpp` |
| `v4l2capture.{h,cpp}` | `src/core/video_source.cpp` + `frame.cpp` |
| `cameragridview.{h,cpp}` | `src/widgets/camera_grid_view.cpp` |
| `mainwindow.{h,cpp}` | `examples/preview-app/mainwindow.{h,cpp}` |
| `cli/` | `examples/preview-app/cli/` |
| `CPMediaCameraPreview.pro` | `CMakeLists.txt` + `packaging/cpmedia-camera.pri.in` |
| `OPTIMIZATION*.md` | `docs/` |
| `android/`、`third_party/{cpmedia,cpbase}` | `archive/` |

---

## 8. 改造中发现并修复的问题

### 8.1 延迟发现后未重新分配通道（关键）

- 现象：真机首次启动报 `No capture devices found`，但 `devices()` 明明能列出 8 路可用节点。
- 原因：`setConfig()` 在发现设备前执行，按 8 个空通道初始化了 `assigned`；
  后续发现设备时 `ensureAssignedLocked()` 只比较 `assigned.size() == channelCount`，
  不会重新分配。
- 修复：记录“本次调用是否刚完成发现”，是则强制重新分配。
- 验证：修复后 8 路 headless 与 UI 均正常。

### 8.2 headless 帧计数语义

- 现象：无 frame callback 时只累加 `dropped`，`frames` 始终为 0，超时逻辑永远失败。
- 修复：无消费者时同时累加 `frames` 与 `dropped`；语义定义为
  `frames = 已出队帧`，`dropped = 未交付给消费者的帧`。
- 验证：真机 `--frames 30` 正常退出 0。

### 8.3 桌面端 GLES 头文件冲突

- 现象：`<GLES2/gl2ext.h>` 在桌面 Qt/GL 环境下重复定义 GL 类型。
- 修复：使用 `QOpenGLFunctions` + 手动定义 `GL_TEXTURE_EXTERNAL_OES`，
  不再直接包含 GLES 扩展头，跨桌面/目标一致。

### 8.4 C++ raw string 分隔符

- 现象：含 `)"` 的正则字面量提前结束 raw string，编译失败。
- 修复：链接正则使用自定义分隔符 `R"rx(...)rx"`。

### 8.5 交叉 sysroot 无 Qt5 CMake 包

- 现象：`find_package(Qt5)` 失败。
- 修复：`FindCpMediaQt5.cmake` 调 `qmake -query` 生成 imported targets，
  moc 优先使用 Qt 安装目录下的 host 可执行文件。

### 8.6 1080p 下 `video10/video11` 无帧

- 现象：8 路 1080p 只有 6 路出帧。
- 对照：用 git 中的旧版程序在真机同样测试，结果完全一致。
- 结论：设备/链路既有能力限制，不是本次 SDK 化回归。

---

## 9. 验证结果

### 9.1 本机

| 项目 | 结果 |
| --- | --- |
| Desktop Release/Debug 构建 | 通过，0 warning |
| 单元测试 | 4/4 通过 |
| core-only 构建（`CPMEDIA_BUILD_WIDGETS=OFF`） | 通过，4/4 测试 |
| 公共 core 头文件 Qt 依赖 | 0 |
| core 导出符号中的 Qt 符号 | 0 |
| 导出符号总数（core） | 58 |

### 9.2 交叉与打包

| 项目 | 结果 |
| --- | --- |
| aarch64 交叉构建 | core / widgets / preview / headless 全部通过 |
| core 运行依赖 | libpthread / libstdc++ / libm / libgcc_s / libc |
| install 树 | 头文件、库、CMake config、pkg-config、`.pri` 齐全 |
| CMake 消费者（core/widgets） | 构建并运行通过 |
| qmake 消费者（core/widgets） | 构建并运行通过 |
| pkg-config | `--cflags --libs` 正确 |

### 9.3 真机

设备：Debian 11 aarch64，kernel 5.10.160，root adb，`media-ctl` 可用。

| 测试 | 结果 |
| --- | --- |
| 设备发现 | 14 个 video 节点，8 个可用（`video0..3` NVP6158、`video8..11` RN6864M） |
| minimal-core | `/dev/video0` 抓取 32 帧，`zero_copy=1`，`dropped=0` |
| 8 路 headless 720p | 8/8，`TEST_OK`，退出码 0 |
| 8 路 headless 1080p | `video0..9` 正常；`video10/11` 0 帧；旧版同样 |
| UI 预览 | 8 宫格、Start/Stop、状态栏、帧计数正常 |
| UI 720 ↔ 1080 切换 | 切换后计数清零并恢复/受限，行为与设备能力一致 |
| 显式 `--devices` | `/dev/video0,/dev/video1` 两路正常 |
| 非法参数 | 退出码 1 |
| 零拷贝 | `dmaBufFd` 导入 EGLImage 成功，`zero_copy=1` |

### 9.4 画面内容核对

设备当前没有接入摄像头信号，两路源都输出纯蓝 NV12：

- 原始帧：`Y=35, U=212, V=114`
- ffmpeg 转 RGB：`(0, 0, 190)`
- SDK 预览渲染：`(13, 26, 191)`

颜色转换正确，蓝色来自输入源，不是渲染错误。

---

## 10. 改造指标

| 指标 | 数值 |
| --- | --- |
| 新增公共头文件 | 11 |
| 新增 C++ 代码（含示例/测试） | 约 4610 行 |
| 新增源码/构建/文档文件 | 48 |
| 删除旧源码文件 | 14 |
| 移除跟踪的构建产物 | 1252 |
| 归档废弃资产 | 约 353 MB（不参与构建） |
| core 导出符号 | 58 |
| core 的 Qt 符号 | 0 |

---

## 11. 风险与限制

1. **设备能力差异**：1080p 下 RN6864M 的第 3/4 路不出帧，属既有硬件/带宽限制。
2. **`media-ctl` 外部依赖**：发现与格式配置需要 `media-ctl` 在 `PATH` 中，格式设置通常需要 root；
   可通过 `configureSensorFormat=false` 关闭。
3. **单一消费者约束**：`CameraSession` 只有一个 frame callback，预览控件占用后应用不能再次订阅；
   后续可扩展为多监听者。
4. **零拷贝生命周期**：零拷贝 `Frame` 不能跨 `stop()` 使用；已在头文件和 README 写明。
5. **拷贝路径的分配开销**：当前每帧新建 `FrameState` + 拷贝缓冲，零拷贝路径无此开销；
   若必须使用拷贝模式，建议后续引入 buffer pool。
6. **ABI 范围**：core 使用 C++17/std 类型，PIMPL 隐藏实现，但没有稳定 C ABI；
   widgets 的 ABI 与 Qt 5.15 绑定。
7. **Android**：v1 不提供 Android 后端，旧资产仅归档。

---

## 12. 后续建议

1. 接入真实摄像头信号，重新做画面内容验收。
2. 若产线必须支持 1080p 全 8 路，单独排查 RN6864M 的 CSI-2 virtual channel / 带宽配置。
3. 为拷贝模式增加 buffer pool，降低高帧率下的内存分配抖动。
4. 视需要提供 C ABI / JNI 包装，便于非 C++ 或 Android 侧集成。
5. 增加 CI：桌面构建 + 单测 + 交叉构建 + 安装树消费者烟测。
6. 可选接入 Doxygen，发布 API 文档站点。
7. 将本次改动按 P0–P6 拆成独立提交，便于回溯和 code review。
