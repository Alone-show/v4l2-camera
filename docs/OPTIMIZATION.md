# 8 路预览 CPU 优化记录

> 历史文档：记录 SDK 化之前的单体 qmake 应用。当前代码结构见根目录 `README.md`。

目标：在 arm64 设备上定位并降低 8 路（4×2 网格）NV12 预览的 CPU 占用。

测试设备：Rockchip 板（4 核 aarch64），屏幕 1024×600，XFCE 桌面，Qt 5.15.2，
Mali-G52（X11+GBM）。8 路来源为 `m00_b_nvp6158`（DVP，video0-3）+
`m00_b_rn6864m`（MIPI CSI-2，video8-11）。

## 排查方法

1. `adb` 连板，确认被测二进制与本地一致（`md5sum`）。
2. **headless / GUI 对照**拆分「采集」与「渲染」两条路径（headless 不显示窗口，不跑 `paintGL`）。
3. GUI 需手动开始预览：设备无 `xdotool`，用 `python3 + ctypes` 调 `libX11`/`libXtst`（XTEST）
   找到窗口并注入 `Tab×3 + Space` 触发 Start。
4. `top -H` 看每个线程；脚本采样 `/proc/<pid>/task/<tid>/stat` 的 utime/stime **3 秒差分**得到 usr/sys。
5. 用对照实验（临时开关）证明热点归属；`perf` 因设备缺 `perf_5.10` 不可用。

## 改动与实测

| # | 改动 | app 进程 | 主线程 | 采集合计 | mali | Xorg | 系统 busy |
|---|---|---|---|---|---|---|---|
| 基线 | 8×QOpenGLWidget、采集 2 次 memcpy、每帧重建纹理 | 143.0 | 67.3 | 58.3 | 16.0 | – | 72.1* |
| ① | 采集零拷贝：回调直接传 mmap 指针 | 117.0 | 65.7 | 33.3 | 16.7 | – | – |
| ② | 单 GL 上下文 + 8 子视口（替 8 个 widget）+ `glTexSubImage2D` | 110.0 | 70.3 | 34.7 | 5.3 | 55.0 | 61.1 |
| ③ | **零拷贝导入 DMA-BUF**（EGLImage + `GL_TEXTURE_EXTERNAL_OES`） | **31.3** | **21.3** | ~2 | 7.0 | 56.7 | **39.6** |

\* 基线系统 busy 为 `top` 瞬时值，仅作参考；app 进程一列均为 3 秒 `/proc` 差分，前后可比。

**净效果：app 进程 143% → 31%（−78%），系统 busy 72% → 40%，idle 28% → 60%。**

### ① 采集零拷贝（`v4l2capture.*`）
`captureLoop` 不再 memcpy 到中间 `m_frameStorage`，直接把 mmap 指针传给回调（`QBUF` 前有效）。
采集线程合计 58.3 → 33.3。

### ② 单 GL 上下文 + 8 子视口（`cameragridview.*` 替换 `cameraview.*`）
8 个 `QOpenGLWidget` 合并为 1 个，`glViewport` 切 4×2；纹理仅尺寸变化时重建，逐帧 `glTexSubImage2D`。
主要收益在 mali 驱动线程 16 → 5；主线程不变（合成不是热点）。
> 附：关闭 XFCE 合成器（`xfwm4 /general/use_compositing`）**无收益**。

### ③ 零拷贝导入 DMA-BUF（关键一步，−79pp）
- `V4l2Capture` 新增 `startDmabuf()`：`VIDIOC_EXPBUF` 导出每个缓冲区为 dma-buf，回调把
  `{fd, index, width, height, stride}` 交给消费者；消费者用完后调用 `queueBuffer(index)` 归还（握手，保证 GPU 采样期间不被覆写）。
- `CameraGridView` 用 `EGLImage`（`EGL_EXT_image_dma_buf_import`，NV12 双平面）+
  `glEGLImageTargetTexture2DOES` 绑定 `GL_TEXTURE_EXTERNAL_OES`，着色器用 `samplerExternalOES`
  直接采样，**Mali 硬件自动 NV12→RGB**，彻底去掉 CPU 上传。EGLImage 按缓冲区索引缓存。
- 驱动能力已探测确认：`EGL_EXT_image_dma_buf_import(_modifiers)` / `EGL_EXT_yuv_surface` /
  `GL_OES_EGL_image_external` / `GL_EXT_YUV_target` 均支持；`VIDIOC_EXPBUF` 在 DVP/MIPI 节点均可导出。
- 独立程序验证：导入后读回像素与原始 YUV 的 BT.601 换算值精确吻合（如 Y=35/U=212/V=114 → B=191）。
- 不支持 EXPBUF 时自动回退到 CPU 上传路径。

## 附带修复
- **headless 自测一直不可用**：`main.cpp` 里 `HeadlessRunner runner` 声明在 `if` 块内，
  在 `exec()` 之前即被析构，定时器随之失效。已提出到 `main` 作用域，headless 现可正常
  「每路都达标才成功」。超时时新增逐路帧数打印。
- 采集节点改为**数值排序**（原先 `video10` 会排在 `video2` 前）。

## 关键结论
- 主线程热点 = NV12 纹理上传（跳过上传后 71% → 19%，约 52pp）；零拷贝导入后该热点消失。
- 采集去一次拷贝收益显著；单 widget 主要省 Mali 驱动线程。
- 剩余：Xorg 呈现 ≈ 0.5 核（占系统大头），采集 ≈ 0.02 核，Mali ≈ 0.07 核。

## 系统级优化：Xorg `AccelMethod` 改为 `exa`（RGA），保留桌面

定位：GUI 下 Xorg ≈ 51–55%，停掉 App 后仅 2.7% → 完全是「App 30fps 全屏呈现经 X 合成」的开销。
`strace -c` 剖析 Xorg：**futex 62.9%**、ioctl 5.4% → 是 glamor 的 GL 合成 + Mali 多线程同步，**不是 DRM 翻转路径**。

参考《Xorg CPU 优化报告》并逐项实测（改 `/etc/X11/conf.list/20-modesetting-normal.conf` 后 `systemctl restart lightdm`）：

| 项 | 结果 |
|---|---|
| `FlipFB "always"` → `"flip"` | Xorg 54→55%，**无效**（全屏 EGL 客户端仍翻页） |
| `+ MaxFlipRate "60"` | Xorg 54%，**无效** |
| `+ AsyncFlipSecond "true"` | 驱动日志 `Option "AsyncFlipSecond" is not used`，不支持 |
| 关 XFCE 合成器 | 54.3%，**无效** |
| **`AccelMethod "glamor"` → `"exa"`** | Xorg 日志 `glamor disabled` / `Using RGA EXA`；**Xorg ≈51% → ≈27–32%**（降约 40%），画面经 `XGetImage` 验证正确（8 tile 颜色与相机纯色一致） |

有效方案即 modesetting 走 **Rockchip RGA 2D 硬件**做 X 的合成，从而保留 XFCE 桌面。

- 生效配置：`/etc/X11/conf.list/20-modesetting-normal.conf`（`/etc/X11/xorg.conf.d/20-modesetting.conf` 软链指向它）。
- 备份：同目录 `...conf.bak`。
- 应用：`systemctl restart lightdm`（`autologin-user=linaro`，桌面自动恢复）。
- 回滚：`cp ...conf.bak ...conf && systemctl restart lightdm`。

系统 busy 由 ≈28–30% 降至 ≈20–24%。
