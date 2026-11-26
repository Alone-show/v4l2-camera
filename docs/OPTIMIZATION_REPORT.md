# 8 路相机预览：改动说明与性能对比报告

> 历史文档：记录 SDK 化之前的单体 qmake 应用。当前代码结构见根目录 `README.md`。

日期：2026-10-14 · 平台：Rockchip 4 核 aarch64（RK3568 类）· Mali-G52 · Debian 11 + XFCE(Xorg) · Qt 5.15.2

---

## 1. 摘要

本次把单路 V4L2 预览示例改造成 **4×2 八路预览**，并做了三轮 CPU 优化与一轮系统级（Xorg）优化：

| 维度 | 优化前 | 优化后 |
|---|---|---|
| App 进程 CPU（8 路 720p） | **143%** | **~28%** |
| Xorg CPU | **~51–55%** | **~27–32%** |
| 系统 busy（4 核） | ~72%* | **~23%** |
| 每帧整帧拷贝 | 3 次 | **0 次**（零拷贝） |
| 每帧纹理分配 | 8 路 ×2 | **0**（仅尺寸变化时） |

\* 优化前系统 busy 为 `top` 瞬时值，仅作参考；其余为 3 秒 `/proc` 差分，前后可比。

---

## 2. 改动清单

### 2.1 代码改动（仓库内）

| 文件 | 类型 | 说明 |
|---|---|---|
| `cameragridview.h/.cpp` | **新增** | 单个 `QOpenGLWidget` + 8 子视口替代 8 个 widget；**零拷贝**：`EGLImage`(`EGL_EXT_image_dma_buf_import`, NV12 双平面) + `glEGLImageTargetTexture2DOES` → `GL_TEXTURE_EXTERNAL_OES`，`samplerExternalOES` 由 Mali 硬件做 NV12→RGB；按缓冲区索引缓存 EGLImage；保留 CPU 上传回退路径 |
| `cameraview.h/.cpp` | **删除** | 被 `cameragridview` 取代 |
| `v4l2capture.h/.cpp` | 修改 | 新增 `startDmabuf()`：`VIDIOC_EXPBUF` 导出 dma-buf，回调交出 `{fd,index,stride}`，消费者 `queueBuffer(index)` 归还（握手，防止渲染期间被覆写）；CPU 路径去掉中间 `m_frameStorage` 拷贝（回调直接传 mmap 指针） |
| `v4l2device.h/.cpp` | 修改 | 解析 `media-ctl -p` 的**链接行**，按「enabled 上游链路」自动识别真采集节点并**回溯到 sensor source pad**；多通道共享 media graph 时按 `(mediaNode, sensorEntity, sensorPad)` 去重；采集节点**数值排序**（`video10` 不再排在 `video2` 前） |
| `mainwindow.h/.cpp` | 修改 | 单路 → 4×2 八路；自动分配设备；全局 720p/1080p；Start All/Stop All；每格字幕；传感器格式去重设置 |
| `main.cpp` | 修改 | **修复既有 bug**：`HeadlessRunner` 原先声明在 `if` 块内，`exec()` 前即析构，headless 定时器失效 |
| `cli/commandlineoptions.*` | 修改 | `--device/--devices`（可重复/逗号分隔）覆盖自动分配；`--resolution` `--frames` `--autostart` |
| `cli/headlessrunner.cpp` | 修改 | headless 改为「**每路都达标**才成功」；超时打印逐路帧数 |
| `sensorformatconfigurer.cpp` | 修改 | 修正 fallback mbus 格式名 `UYVY_82X8` → `UYVY8_2X8` |
| `CPMediaCameraPreview.pro` | 修改 | 源文件列表更新；链接 `-lEGL -lGLESv2` |
| `README.md` | 修改 | 8 路说明 + 零拷贝说明 |
| `OPTIMIZATION.md` | 新增 | 排查方法与优化过程记录 |
| `OPTIMIZATION_REPORT.md` | 新增 | 本文件 |

### 2.2 系统级改动（设备上，非仓库）

| 项 | 路径 | 改动 |
|---|---|---|
| Xorg 配置 | `/etc/X11/conf.list/20-modesetting-normal.conf`（`/etc/X11/xorg.conf.d/20-modesetting.conf` 软链指向它） | `AccelMethod`：`glamor` → **`exa`**（走 Rockchip RGA 2D） |
| 备份 | `/etc/X11/conf.list/20-modesetting-normal.conf.bak` | 原始 glamor 配置，供回滚 |

其余 `DRI "2"` / `FlipFB "always"` / `MaxFlipRate`（注释）均保持原样（实测无效或被驱动忽略）。

### 2.3 提交记录

```
f7f6e4e  feat: 8路预览 + CPU 优化(采集零拷贝/单GL widget)
8eea8a9  perf: 零拷贝导入 DMA-BUF (EGLImage + GL_TEXTURE_EXTERNAL_OES)
cdf5ae6  docs: 记录 Xorg 优化实测(glamor->exa/RGA, Xorg ~51%->~30%, 保留桌面)
```

---

## 3. 性能对比（8 路 720p，GUI，3 秒 `/proc` 差分）

### 3.1 应用内优化

| 阶段 | 改动要点 | App 进程 | 主线程 | 采集线程合计 | Mali | Xorg |
|---|---|---|---|---|---|---|
| 基线 | 8×QOpenGLWidget；采集 2 次 memcpy；每帧 `glTexImage2D`；每帧 3 次整帧拷贝 | 143.0 | 67.3 | 58.3 | 16.0 | ~51–55 |
| ① | 采集零拷贝（回调直传 mmap 指针） | 117.0 | 65.7 | 33.3 | 16.7 | — |
| ② | 单 GL widget + 8 子视口；`glTexImage2D`→`glTexSubImage2D` | 110.0 | 70.3 | 34.7 | 5.3 | ~55 |
| ③ | **DMA-BUF 零拷贝导入（EGLImage / 外部纹理）** | **31.3** | 21.3 | ~2 | 7.0 | ~55 |
| ④ | **Xorg `AccelMethod=exa`（RGA，系统级）** | 28.3 | 17.7 | ~2 | 7.7 | **~27–32** |

要点：
- ① 采集线程合计 58→33；
- ② 主要降 Mali 驱动线程 16→5（少建 7 个上下文/FBO）；
- ③ 主线程热点（NV12 上传）消除，App 骤降 110→31；
- ④ Xorg 合成改走 RGA，Xorg 减半。

### 3.2 关键对照实验

| 实验 | 结论 |
|---|---|
| 跳过纹理上传（对照） | 主线程 **71% → 19%**，即约 52pp 是 NV12 上传 → 促成 ③ 零拷贝 |
| headless vs GUI 对照 | 采集链路 ≈0.34 核；渲染/呈现链路 ≈1.1 核 |
| 停掉 App | Xorg **2.7%** → 证明 Xorg 的 ~0.5 核完全来自 App 呈现 |
| `strace -c Xorg` | futex 62.9%、ioctl 5.4% → 是 glamor GL 合成 + Mali 线程同步，**非翻转** |

### 3.3 Xorg 配置逐项实测（保留桌面）

| 配置项 | 结果 |
|---|---|
| `FlipFB "always"` → `"flip"` | Xorg 54→55%，**无效** |
| `+ MaxFlipRate "60"` | Xorg 54%，**无效** |
| `+ AsyncFlipSecond "true"` | 驱动日志 `not used`（不支持） |
| 关闭 XFCE 合成器 | 54.3%，**无效** |
| **`AccelMethod "exa"`（RGA）** | **Xorg ~51% → ~27–32%（降约 40%）** ✅ |

### 3.4 最终 CPU 分布（环境：8 路 720p GUI，最优化配置）

| 进程 | 占比 |
|---|---|
| App（主线程 ≈18% + Mali ≈8% + 采集 ≈2%） | ~28% |
| Xorg（RGA 合成） | ~27–32% |
| 系统 busy（4 核） | ~23% |

---

## 4. 验证

| 项 | 方法 | 结果 |
|---|---|---|
| 交叉编译 | `cpdevice-aarch64-gnu-g++` clean build | 0 warning/error，ELF aarch64 |
| 零拷贝机制 | 独立程序导入 NV12 dma-buf 后读回像素 | 与 BT.601 换算精确吻合（Y=35/U=212/V=114 → B=191） |
| headless 自测 | `--autostart --frames N` | 8 路全部 `TEST_OK`，退出 0 |
| 画面正确性 | `XGetImage` 抓屏 | 8 tile 颜色 `#0d1abf` / `#1d2acf`，与相机原始帧一致 |
| 桌面保留 | lightdm `autologin-user=linaro` | 重启 X 后自动回桌面 ✅ |

---

## 5. 构建 / 运行 / 回滚

### 构建（arm64 Linux 交叉）
```sh
mkdir -p build-linux && cd build-linux
/home/my/compling/cpdevice-cross/sysroot/usr/lib/qt5/bin/qmake \
  -spec cpdevice-aarch64-gnu-g++ ../CPMediaCameraPreview.pro
make -j"$(nproc)"
```

### 运行
```sh
./CPMediaCameraPreview                                # 8 宫格 GUI
./CPMediaCameraPreview --autostart --frames 30        # headless 自测
./CPMediaCameraPreview --resolution 1080 --autostart --frames 30
./CPMediaCameraPreview --devices /dev/video0,/dev/video1 --autostart --frames 30
```

### 回滚 Xorg 配置（设备）
```sh
cp /etc/X11/conf.list/20-modesetting-normal.conf.bak \
   /etc/X11/conf.list/20-modesetting-normal.conf
systemctl restart lightdm
```

---

## 6. 结论与后续

- 已达成：8 路 720p 预览下 App ≈28%、Xorg ≈30%、系统 busy ≈23%，桌面完整保留。
- 已修复的既有问题：headless 作用域 bug、采集节点字符串排序。
- 可选进一步优化（保留桌面）：
  1. **App 限帧**（30→15fps）：Xorg 与绘制近似线性下降（预计 Xorg ~30%→~15%）。
  2. **App 改用原生 `QOpenGLWindow`** 替代 `QOpenGLWidget`：可能再省一次 FBO→窗口合成。
- 不建议：EGLFS/Weston 可把 Xorg 归零，但会**去掉 XFCE 桌面**。
