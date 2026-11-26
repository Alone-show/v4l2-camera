# 8 路相机预览优化详解（项目经验）

> 历史文档：记录 SDK 化之前的单体 qmake 应用。当前代码结构见根目录 `README.md`。

> 配套文档：`OPTIMIZATION.md`（过程记录）、`OPTIMIZATION_REPORT.md`（改动与对比总表）。
> 本文件逐笔说明「为什么改 / 改了什么（diff） / 有什么作用 / 优化了多少 / 经验」。

平台：Rockchip 4 核 aarch64 · Mali-G52 · Debian 11 + XFCE(Xorg) · Qt 5.15.2。
场景：8 路 NV12 摄像头预览，4×2 网格，720p。

---

## 0. 起点与终点

**原本（起点）**
- 单路预览：1 个 `CameraView`（`QOpenGLWidget`）→ 1 个 `V4l2Capture`（`/dev/video0`）。
- 采集：每帧 `memcpy` 到 `m_frameStorage`，再 `memcpy` 到 `CameraView` 的 `QByteArray`，`paintGL` 里再拷一次。
- 渲染：每帧 `glTexImage2D` 重建纹理。
- 设备发现：`media-ctl` 只取「最后一个 source pad」，多通道会串味。

**现在（终点，8 路 720p）**

| 指标 | 原本 | 现在 |
|---|---|---|
| App 进程 CPU | 143%（8 路基线） | **~28%** |
| 主线程 | 67% | **~18%** |
| Xorg | ~51–55% | **~30%** |
| 每帧整帧拷贝 | 3 次 | **0 次** |
| 每帧纹理分配 | 16 次 | **0 次** |

---

## 1. 单路 → 8 路：依赖 `media-ctl` 拓扑的正确解析

### 背景 / 原本的问题
原 `v4l2device.cpp::parseMediaTopology()` 只解析 `padN: Source`，并且用一个变量保存 **最后一个** source pad：

```cpp
const QRegularExpression padRe(QStringLiteral("^\\s*pad(\\d+): Source"));
...
if (padMatch.hasMatch()) {
    entity.sourcePad = padMatch.captured(1).toInt();   // ← 被后续 pad 覆盖
}
...
// 所有 video 节点共用同一个 sensor entity + 同一个 pad
info->sensorEntity = sensor->name;
info->sensorPad    = sensor->sourcePad;
```

本板子的拓扑是多通道共享一片 media graph：

- `/dev/media0`：`m00_b_nvp6158`（1 个实体，**pad0..3**）→ `/dev/video0..3`
- `/dev/media1`：`m00_b_rn6864m` → `rockchip-csi2-dphy0` → `rockchip-mipi-csi2`（pad1..4）→ `/dev/video8..11`
- 干扰节点：`rkcif_tools_id*`（无 enabled 链路）、`rkcif-mipi-luma`

**后果**：8 路会全被指向同一个 pad，`media-ctl` 设置格式只对一路生效；且会把 `rkcif_tools` 误当采集节点。

### 改动（diff）
```diff
 struct V4l2DeviceInfo
 {
     ...
     bool multiPlanar = false;
+    bool captureEnabled = false;
 
     bool hasSensor() const { return !sensorEntity.isEmpty() && sensorPad >= 0; }
+    bool isUsable() const { return hasSensor() && captureEnabled; }
 };
```
```diff
-const QRegularExpression padRe(QStringLiteral("^\\s*pad(\\d+): Source"));
+const QRegularExpression padRe(QStringLiteral("^\\s*pad(\\d+): (Sink|Source)"));
+const QRegularExpression outLinkRe(QStringLiteral("^\\s*->\\s*\"([^\"]+)\":(\\d+)\\s*\\[(.*)\\]"));
+const QRegularExpression inLinkRe (QStringLiteral("^\\s*<-\\s*\"([^\"]+)\":(\\d+)\\s*\\[(.*)\\]"));
```
```diff
-// 每个 video 节点绑定同一个 sensor pad
-info->sensorEntity = sensor->name;
-info->sensorPad = sensor->sourcePad;
+// 由 capture 节点沿 Sink 链路回溯到 Sensor 实体，得到该路专属的 source pad
+const LinkInfo *upstream = enabledUpstreamLink(links, entity.name);
+if (upstream == nullptr) continue;                 // 无 enabled 上游链路 → 非采集节点
+(*byNode)[index].captureEnabled = true;
+resolveSensor(entities, links, upstream->sourceEntity, upstream->sourcePad, &(*byNode)[index]);
```

### 作用
- 自动识别**恰好 8 个**真采集节点：`video0..3`（nvp6158 pad0..3）、`video8..11`（rn6864m pad0），并给出每路专属的 `sensorEntity + sensorPad + mbusFormat`。
- `rkcif_tools_*` / `rkcif-mipi-luma` 因无 enabled 链路自动被排除。

### 优化/效果
离线用真实 `media-ctl -p` 输出验证，解析结果与手工核对完全一致：

```
video0  -> m00_b_nvp6158 3-0030  pad0
video1  -> m00_b_nvp6158 3-0030  pad1
video2  -> m00_b_nvp6158 3-0030  pad2
video3  -> m00_b_nvp6158 3-0030  pad3
video8  -> m00_b_rn6864m 3-002c  pad0
video9  -> m00_b_rn6864m 3-002c  pad0
video10 -> m00_b_rn6864m 3-002c  pad0
video11 -> m00_b_rn6864m 3-002c  pad0
usable = 8
```

### 经验
- 多通道解码芯片的 media graph 里，pad 与 video 节点的对应关系**必须解析链接行**（`->` / `<-`），不能靠名字猜。
- 判断「是不是真采集节点」用「**是否有 enabled 上游链路**」最稳，天然过滤掉 `*_tools_*`、`*luma` 等辅助节点。

---

## 2. 采集链路：把每帧 2 次 `memcpy` 降到 0

### 2a. 去掉中间缓冲（1 次拷贝）
**原本**
```cpp
// captureLoop：DQBUF 后先 memcpy 到 m_frameStorage，再回调
std::memcpy(m_frameStorage.data(), m_buffers[buf.index].start, bytesUsed);
m_frameCallback(m_frameStorage.data(), bytesUsed);
// CameraView：回调里再 memcpy 进双缓冲
```

**改动（diff）**
```diff
-        if (bytesUsed > 0 && bytesUsed <= m_frameStorage.size() && m_frameCallback) {
-            std::memcpy(m_frameStorage.data(), m_buffers[buf.index].start, bytesUsed);
-            m_frameCallback(m_frameStorage.data(), static_cast<int>(bytesUsed));
-        }
+        const Buffer &buffer = m_buffers[buf.index];
+        if (bytesUsed > 0 && bytesUsed <= buffer.length && m_frameCallback) {
+            // 直接把 dequeued 的 mmap 指针交给消费者（QBUF 前有效），省掉一次拷贝
+            m_frameCallback(static_cast<const std::uint8_t *>(buffer.start),
+                            static_cast<int>(bytesUsed));
+        }
```
```diff
-    std::vector<std::uint8_t> m_frameStorage;
```

**效果**：采集线程合计 **58.3% → 33.3%**，App 进程 143% → 117%。

### 2b. dma-buf 零拷贝（0 次拷贝）
**原因**：CPU 拷贝只是搬数据；NV12 的 YUV→RGB 完全可以在 GPU 里做，数据根本不必进 CPU。

**改动（diff）**：新增 `startDmabuf()`，用 `VIDIOC_EXPBUF` 把每个 V4L2 缓冲区导出为 dma-buf，回调只交出描述符，消费者用完通过 `queueBuffer()` 归还（**握手**，避免 GPU 采样期间驱动覆写同一缓冲）。
```diff
+    struct DmabufFrame { int fd; int index; int width; int height; unsigned int stride; };
+    using DmabufFrameCallback = std::function<void(const DmabufFrame &frame)>;
+    bool startDmabuf(const QString &devicePath, int width, int height,
+                     const DmabufFrameCallback &onFrame, const ErrorCallback &onError);
+    void queueBuffer(int index);   // 消费者归还缓冲
     struct Buffer { void *start; size_t length; int fd = -1; };
```
```diff
         if (dmabuf) {
+            v4l2_exportbuffer exp{};
+            exp.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
+            exp.index = i; exp.plane = 0; exp.flags = O_CLOEXEC;
+            if (!xioctl(m_fd, VIDIOC_EXPBUF, &exp)) return false;   // 导出 dma-buf
+            m_buffers[i].fd = exp.fd;
         } else {
             void *mapped = mmap(...);                               // CPU 路径
         }
```
```diff
+        if (m_dmabufCallback) {
+            DmabufFrame frame{ m_buffers[buf.index].fd, buf.index, m_width, m_height, m_stride };
+            m_dmabufCallback(frame);   // 不再立刻 QBUF，交给消费者 queueBuffer()
+        }
```

**能力探测（上板实测）**：`VIDIOC_EXPBUF` 在 DVP/MIPI 节点均可导出；EGL 侧 `EGL_EXT_image_dma_buf_import(_modifiers)` / `GL_OES_EGL_image_external` 均支持。

**效果**：见第 4 笔（与渲染侧零拷贝一起体现）。

### 经验
- 「零拷贝」的边界是 CPU：只要数据进了 CPU 内存就至少一次拷贝。要真正零拷贝，必须让 GPU/RGA 直接消费 dma-buf。
- 释放 dma-buf 给驱动（QBUF）的时机要用**握手**，不能立即 QBUF，否则 GPU 还在采样、驱动已经把新帧写进去了（撕裂/花屏）。

---

## 3. 渲染架构：8 个 `QOpenGLWidget` → 1 个 + 8 子视口

### 背景 / 原本
8 个独立 `QOpenGLWidget` = 8 个 GL 上下文 + 8 个 FBO，Qt 每帧要合成 8 份。

### 改动
- 新增 `cameragridview.{h,cpp}`：一个 `QOpenGLWidget` 内部持有 8 个 `Channel`（各含纹理、双缓冲、互斥锁），`paintGL` 用 `glViewport` 把画布切成 4×2 逐路绘制。
- 删除 `cameraview.{h,cpp}`。

```diff
-  MainWindow: 8 × CameraView（各自 GL 上下文）
-  CameraView: 单路 capture + 纹理 + 着色器
+  MainWindow: 1 × CameraGridView + 8 个字幕 QLabel
+  CameraGridView::paintGL():
+      for (i = 0..7) {
+          glViewport(tileX, tileY, vw, vh);      // 子视口
+          ... 上传该路纹理 ...
+          glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
+      }
```

```diff
  CPMediaCameraPreview.pro
-    cameraview.cpp
+    cameragridview.cpp
```

### 作用
- 单 GL 上下文、单 FBO、单次窗口合成。
- **效果**：Mali 驱动线程 **16% → 5.3%**；App 110%。主线程几乎不变——说明**合成不是主线程热点**（这点很关键，见第 5 笔）。

### 经验
- 嵌入式上少建 GL 上下文/FBO 是实打实的省；但不要想当然认为「合并 widget 一定大幅降 CPU」，要先用数据验证热点在哪。

---

## 4. 纹理上传方式：`glTexImage2D` 每帧重建 → `glTexSubImage2D` + 预分配双缓冲

### 背景 / 原本
```cpp
// CameraView::onFrame —— 每帧堆分配 + 整帧拷贝
m_frame = QByteArray(reinterpret_cast<const char *>(buffer), size);
// CameraView::paintGL —— 又整帧拷贝一次 + 每帧重建纹理
QByteArray frame; { QMutexLocker lock(&m_frameMutex); frame = m_frame; }
glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE, w, h, 0, GL_LUMINANCE, GL_UNSIGNED_BYTE, frame.constData());
```

### 改动（diff）
```diff
-    QByteArray m_frame;
+    std::vector<std::uint8_t> m_frames[2];   // 预分配双缓冲
+    int m_frontIndex = 0;
+    bool m_hasFrame = false;
+    int m_textureWidth = 0, m_textureHeight = 0;
```
```diff
 void CameraView::paintGL() {
-    QByteArray frame; { QMutexLocker lock(&m_frameMutex); frame = m_frame; }   // 去掉一次拷贝
-    glTexImage2D(... , frame.constData());                                    // 每帧重建
+    ensureTextures(w, h);                                                     // 仅尺寸变化时 glTexImage2D
+    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_LUMINANCE, GL_UNSIGNED_BYTE, data);
 }
```

### 作用 / 效果
- 每帧整帧拷贝 3 次 → 1 次（此笔）；纹理分配 16 次/帧 → ~0。
- 为后续零拷贝做准备。

### 经验
- `glTexImage2D` 会重新分配纹理存储，逐帧调用非常贵；应该**只在分辨率/尺寸变化时**用 `glTexImage2D` 分配，逐帧用 `glTexSubImage2D`。
- 大帧缓冲不要用会频繁 `malloc/free` 的容器（如每次赋值的 `QByteArray`），用**预分配双缓冲 + 指针翻转**。

---

## 5. 关键一击：NV12 纹理上传归零（EGLImage 零拷贝导入）

### 背景 / 定量定位
用对照实验证明热点：**跳过 `glTexSubImage2D`** 后，主线程 **71% → 19%**，即约 **52pp（≈0.5 核）**全花在每帧 16 次 NV12 上传上。Xorg 侧 `strace` 也显示是 glamor GL 合成。

### 改动
`CameraGridView` 用 `EGLImage`（`EGL_EXT_image_dma_buf_import`，NV12 双平面）绑定到 `GL_TEXTURE_EXTERNAL_OES`，着色器 `samplerExternalOES` 采样，**Mali 硬件自动 NV12→RGB**，按缓冲区索引缓存 EGLImage：

```c
EGLint attrs[] = {
    EGL_WIDTH, w, EGL_HEIGHT, h,
    EGL_LINUX_DRM_FOURCC_EXT, DRM_FORMAT_NV12,
    EGL_DMA_BUF_PLANE0_FD_EXT, fd, EGL_DMA_BUF_PLANE0_OFFSET_EXT, 0,   EGL_DMA_BUF_PLANE0_PITCH_EXT, stride,
    EGL_DMA_BUF_PLANE1_FD_EXT, fd, EGL_DMA_BUF_PLANE1_OFFSET_EXT, w*h, EGL_DMA_BUF_PLANE1_PITCH_EXT, stride,
    EGL_NONE };
EGLImageKHR img = eglCreateImageKHR(dpy, EGL_NO_CONTEXT, EGL_LINUX_DMA_BUF_EXT, NULL, attrs);
glEGLImageTargetTexture2DOES(GL_TEXTURE_EXTERNAL_OES, img);
```
```diff
+// 外部纹理着色器（Mali 硬件做 YUV→RGB）
+#extension GL_OES_EGL_image_external : require
+uniform samplerExternalOES extTexture;
+void main(){ gl_FragColor = texture2D(extTexture, textureCoord); }
```
（保留 CPU 上传路径作为 `VIDIOC_EXPBUF` 不支持时的回退。）

### 验证
独立程序导入后读回像素，与原始 YUV 的 BT.601 换算**精确吻合**（Y=35/U=212/V=114 → B=191）；App 内 `XGetImage` 抓屏得到 8 路 tile 颜色 `#0d1abf`/`#1d2acf`，同样吻合。

### 优化/效果（本笔最大）
| | 之前 | 之后 |
|---|---|---|
| 主线程 | 70% | **21%** |
| App 进程 | 110% | **31%** |
| 系统 busy | 61% | **40%** |

### 经验
- 嵌入式 YUV 预览的 CPU 大头往往就是**纹理上传**；先做对照实验（跳过上传）确认，再上 EGLImage/dma-buf。
- Mali 的外部纹理会**自动做 NV12→RGB**，着色器不需要手写 YUV 矩阵；但不同驱动/扩展组合语义可能不同，**必须单独写程序验证读回值**。
- 要拿到 dma-buf 得先用 `VIDIOC_EXPBUF`；这块能力也要先探测，不要假设。

---

## 6. 系统级：Xorg `AccelMethod` 由 `glamor` 改为 `exa`（RGA）

### 背景 / 原本
GUI 下 Xorg 稳定 ~51–55%，**停掉 App 后仅 2.7%** → 完全来自「App 30fps 全屏呈现」。`strace -c Xorg`：`futex 62.9%`、`ioctl 5.4%` → 是 glamor 的 GL 合成 + Mali 多线程同步，**不是 DRM 翻转**。

### 改动（设备配置 diff）
```diff
 Section "Device"
     Identifier  "Rockchip Graphics"
     Driver      "modesetting"
-    Option      "AccelMethod"    "glamor"
+    Option      "AccelMethod"    "exa"
     Option      "DRI"            "2"
     Option      "FlipFB"         "always"
 #    Option      "MaxFlipRate"   "60"
 EndSection
```
文件：`/etc/X11/conf.list/20-modesetting-normal.conf`（`xorg.conf.d/20-modesetting.conf` 软链指向它）。
生效：`systemctl restart lightdm`（`autologin-user=linaro`，桌面自动恢复）。

### 逐项实测（都要保留桌面所以都试了）
| 配置项 | Xorg | 结论 |
|---|---|---|
| `FlipFB flip` | 54→55% | 无效 |
| `+ MaxFlipRate 60` | 54% | 无效 |
| `+ AsyncFlipSecond true` | — | 驱动报 `not used` |
| 关 XFCE 合成器 | 54.3% | 无效 |
| **`AccelMethod exa`（RGA）** | **~27–32%** | ✅ 有效 |

### 优化/效果
**Xorg ~51% → ~27–32%（降约 40%）**，系统 busy ~30% → ~23%，桌面完整保留，画面正确。

### 经验
- 参考别人的报告要**逐项复现验证**：那份报告的 `FlipFB/MaxFlipRate/AsyncFlipSecond` 方案在我们「单全屏 EGL 客户端」场景**全部无效**。
- 定位系统级 CPU 要先做「关掉被测进程看底噪」的对照，再用 `strace -c` 看是内核态还是用户态热点。
- 同一 SoC 上 `glamor`(GPU) 不一定是 X 合成的最优解；`exa`(RGA 2D) 在这块板子上 CPU 低得多。

---

## 7. 顺带修复的既有 bug

### 7a. headless 自测一直不可用（`main.cpp`）
**原因**：`HeadlessRunner` 声明在 `if` 块内，**在 `exec()` 之前就析构**，其 `QTimer` 随之失效，headless 永远不会触发「达标/超时」。
```diff
     MainWindow window;
+    // runner 必须活到事件循环之后，否则 timer 在 exec() 前就被销毁
+    HeadlessRunner runner(&window, options);
     if (options.autostart) {
-        HeadlessRunner runner(&window, options);
         QObject::connect(&runner, &HeadlessRunner::finished, &application, &QCoreApplication::exit);
         runner.start();
     }
```
验证：`--autostart --frames 30` 现在 8 路全部 `TEST_OK`、退出 0。

### 7b. 采集节点按**字符串**排序（`v4l2device.cpp`）
**原因**：`video10` 排在 `video2` 前 → 通道顺序错乱。
```diff
-    videoNodes.sort();
+    std::sort(videoNodes.begin(), videoNodes.end(),
+              [](const QString &a, const QString &b) { return videoNodeIndex(a) < videoNodeIndex(b); });
```
结果：通道顺序恢复 `video0,1,2,3,8,9,10,11`。

### 7c. mbus 格式名拼写（`sensorformatconfigurer.cpp`）
```diff
-constexpr char kDefaultMbusFormat[] = "UYVY_82X8";
+constexpr char kDefaultMbusFormat[] = "UYVY8_2X8";
```

### 7d. CLI：单 `--device` → `--device/--devices`（可重复/逗号分隔）
```diff
-    QString device = QStringLiteral("/dev/video0");
+    QStringList devices;   // 空 = 自动发现
```
默认纯自动发现，`--devices` 仅用于覆盖。

### 经验
- **作用域生命周期**是 C++/Qt 最常见的隐形 bug：栈对象在 `exec()` 前析构会让事件驱动逻辑「静默失效」，且没有任何报错。写「先 start 再 exec」的模式时，对象必须活到 `exec()` 之后。
- 设备名/节点名排序一律用**数值**，别用字符串默认序。

---

## 8. 量化总表（8 路 720p，GUI，3 秒 `/proc` 差分）

| 阶段 | 改动 | App | 主线程 | 采集线程 | Mali | Xorg | 系统 busy |
|---|---|---|---|---|---|---|---|
| 基线 | 8×widget / 2×memcpy / 每帧 `glTexImage2D` | 143.0 | 67.3 | 58.3 | 16.0 | ~51–55 | ~72* |
| ① | 采集去中间拷贝 | 117.0 | 65.7 | 33.3 | 16.7 | — | — |
| ② | 单 GL widget + 子视口 + `glTexSubImage2D` | 110.0 | 70.3 | 34.7 | 5.3 | ~55 | ~61 |
| ③ | **DMA-BUF 零拷贝导入** | **31.3** | 21.3 | ~2 | 7.0 | ~55 | ~39.6 |
| ④ | **Xorg exa/RGA（系统级）** | **28.3** | 17.7 | ~2 | 7.7 | **~27–32** | **~23** |

\* 基线系统 busy 为 `top` 瞬时值，仅作参考。

关键对照实验：
- 跳过纹理上传：主线程 **71% → 19%**（≈52pp 是上传）。
- 停掉 App：Xorg **2.7%**（Xorg 开销全来自 App 呈现）。

---

## 9. 复现与回滚

**构建（arm64 Linux 交叉）**
```sh
mkdir -p build-linux && cd build-linux
/home/my/compling/cpdevice-cross/sysroot/usr/lib/qt5/bin/qmake \
  -spec cpdevice-aarch64-gnu-g++ ../CPMediaCameraPreview.pro
make -j"$(nproc)"
```

**运行**
```sh
./CPMediaCameraPreview                                  # 8 宫格 GUI
./CPMediaCameraPreview --autostart --frames 30          # headless 自测
./CPMediaCameraPreview --resolution 1080 --autostart --frames 30
./CPMediaCameraPreview --devices /dev/video0,/dev/video1 --autostart --frames 30
```

**Xorg 回滚**
```sh
cp /etc/X11/conf.list/20-modesetting-normal.conf.bak \
   /etc/X11/conf.list/20-modesetting-normal.conf
systemctl restart lightdm
```

---

## 10. 经验清单（沉淀）

1. **先量化、再动刀**：用 headless/GUI 对照拆分采集/渲染；用跳过某个操作（如纹理上传）定位热点；用 `strace -c` 区分内核态/用户态。
2. **零拷贝的边界是 CPU**：数据进 CPU 内存就至少一次拷贝；要真零拷贝就让 GPU/RGA 直接消费 dma-buf（`VIDIOC_EXPBUF` + `EGLImage`）。
3. **能力先探测**：`EGL_EXT_image_dma_buf_import`、`VIDIOC_EXPBUF`、驱动是否支持某 Xorg 选项，都要写小程序/看日志先确认，别假设。
4. **驱动会自动做事**：Mali 外部纹理自动 NV12→RGB；但要用独立程序验证读回值，别只信文档。
5. **GL 用法**：`glTexSubImage2D` 逐帧、`glTexImage2D` 仅尺寸变化；大缓冲用预分配双缓冲而非频繁分配。
6. **生命周期**：栈对象必须活到 `exec()` 之后；这类 bug 无报错，靠「最小复现 + 定时器不触发」定位。
7. **别人的优化报告要逐项复现**：那份 Xorg 报告的四项配置对「单全屏 EGL 客户端」全部无效，真正的解法是换 X 合成后端（glamor→RGA）。
8. **保留约束优先**：用户要求保留桌面，就不能上 EGLFS/Weston，只能在 X 内找杠杆（最终是 `AccelMethod exa`）。
