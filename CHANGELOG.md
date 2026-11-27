# 更新日志

## 2.0.0

- `CameraManager(index)` 替换 `CameraSession`；一个实例管理一路采集，可独立启停。
- Qt 预览改用 `CameraGridView::submitFrame(cell, frame)`，由应用决定相机和网格位置的对应关系。
- 这是 API/ABI 不兼容变更，Linux 共享库 SONAME 升为 `.so.2`。

## 1.0.0

首个 SDK 版本。

- 将原来的单一 qmake 应用拆分为 `cpmedia-camera-core`（无 Qt）和可选的
  Qt 库 `cpmedia-camera-widgets`。
- 提供 C++17 公共 API，使用 `std::` 类型、PIMPL、导出宏和带版本号的共享库
  （`libcpmedia-camera-core.so.1`）。
- 新增 `VideoSource` 和引用计数 `Frame` 句柄，替代 `V4l2Capture` /
  `DmabufFrame`。
- 新增 `CameraSession`，负责设备发现、通道分配、sensor 格式去重、分辨率切换
  和每通道统计（原先位于 `MainWindow`）。
- `CameraGridView` 现在只负责渲染；session 通道数和网格尺寸均可配置。
- 新增 CMake 构建、install/export 包、pkg-config 文件、qmake `.pri`，
  以及 cpdevice aarch64 sysroot 的交叉工具链。
- 新增 `FindCpMediaQt5.cmake`，支持没有 CMake 包文件的 qmake 版 Qt 安装。
- 新增单元测试：拓扑解析、sensor 命令构造、Frame 引用计数、公共头文件，
  以及安装树消费者烟测。
- 新增 `examples/headless-capture`（无 Qt）和 `examples/minimal-core`。
- `CPMediaCameraPreview` 保留原有 CLI、输出行和退出码。
- Android / vendor 资产移入 `archive/` 退役。
