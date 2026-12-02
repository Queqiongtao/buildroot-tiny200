# 变更记录 2026-12-02：掌上 UI 与开机自启动

- 日期：2026-12-02
- 主题：新增中文 iOS 风格掌上 UI，开机自动启动，并精简 rootfs
- 相关改动：
  - `package/handheld-ui/`
  - `package/Config.in`
  - `package/lvgl/lv_conf.h`
  - `package/lvgl/lvgl.mk`
  - `package/lvgl/0001-linux-drm-require-master-and-fix-flush.patch`
  - `package/lvgl/0002-refr-skip-fully-occluded-screen.patch`
  - `package/handheld-ui/handheld-ui.mk`
  - `board/liulianpi/f1c100s/liulianpi_defconfig`

## 目标

- 上电后自动进入主界面，不再需要手工运行 demo
- 中文 UI，1024×600，GT911 触摸
- 主界面采用 iOS 风格：状态栏、图标网格、Dock、圆角卡片
- 首版应用：设置、文件、时钟、计算器、关于
- WiFi、电池、背光亮度先保留 UI 占位，等硬件确定后接入

## rootfs 精简

当前 rootfs 从 6.7MiB 降到 **3,698,688 B（约 3.5MiB）**，余量约 3.5MiB。

移除/关闭：

- `BR2_PACKAGE_GDB` / `BR2_PACKAGE_GDB_SERVER`
- `BR2_PACKAGE_HAVEGED`
- `BR2_PACKAGE_UMTPRD`
- `BR2_PACKAGE_LIBV4L` / `BR2_PACKAGE_LIBV4L_UTILS`
- `BR2_PACKAGE_FSWEBCAM`
- `BR2_PACKAGE_EUDEV_ENABLE_HWDB`（`hwdb.bin` 解压后 8.2MB）
- `BR2_PACKAGE_LVGL_DEMO`（由 `handheld-ui` 替代）

保留：

- `BR2_PACKAGE_TSLIB`、`BR2_PACKAGE_EVTEST`、`BR2_PACKAGE_FB_TEST_APP`
- `BR2_PACKAGE_VDEC_SELFTEST`（`mp4play`/`vdec_selftest`）
- `BR2_PACKAGE_LIBDRM_INSTALL_TESTS`（`modetest`）
- `BR2_PACKAGE_TINYALSA`

> 如果是在旧的 `output/` 上增量构建，已经安装到 `output/target` 的旧包文件
> 不会因为从 defconfig 移除而自动删除；需要手动清理或 `make clean`。
> 本次已经清理当前构建目录。

## 包结构

```text
package/handheld-ui/
  Config.in
  handheld-ui.mk
  src/
    main.c
    font_zh_16.c
    LICENSE
    rootfs/
      etc/init.d/S99ui
      usr/bin/ui-supervisor
```

`handheld-ui` 依赖 `lvgl`、`tinyalsa` 和 `libdrm`，静态链接 `liblvgl.a`。

## 开机自启动

启动顺序：

```text
S10udev
S99sdcard     挂载 /mnt/sd
S99ui         启动 ui-supervisor
  └─ ui-supervisor
      └─ handheld-ui
```

- `S99ui start/stop/restart` 控制 UI
- `ui-supervisor` 在 UI 崩溃后自动重启
- UI 正常退出（状态 0）时 supervisor 退出，回到串口控制台
- 连续失败 5 次后停止重启，保留串口调试
- UI 启动时优先等待 `/dev/dri/card0`，失败回退 `/dev/fb0`；同时等待 `/dev/input/event0`

## 显示后端

- 优先使用 LVGL Linux DRM：`/dev/dri/card0`
- 双 dumb buffer + atomic page flip，避免 fbdev 的全屏 memcpy 和撕裂
- **不要预打开 `card0` 或对额外的 fd 调 `drmSetMaster()`**：DRM master 是
  per-fd 的，`DRM_IOCTL_MODE_ATOMIC` 只允许 master fd；预打开会让 LVGL
  自己打开的 fd 变成非 master，首次 commit 返回 `-EACCES`
- LVGL 在 `drm_setup()` 里对自己的 fd 调 `drmSetMaster()`，失败则回退 fbdev
- 打开 LVGL `LV_LOG_LEVEL_ERROR` 日志；commit 失败时清空 `req` / `act_buf`，
  避免 `drm_flush_wait()` 永久阻塞
- 保留 `LV_USE_LINUX_FBDEV` 作为回退；DRM 初始化失败自动走 `/dev/fb0`
- LVGL 颜色格式为 RGB565（`LV_COLOR_FORMAT_DEFAULT`），DRM 使用
  `DRM_FORMAT_RGB565`；单块 dumb buffer 1,228,800 B，双 buffer
  2,457,600 B；LCD 排线仍是 RGB666，由 sun4i backend 从 RGB565 转换输出
- LVGL 核心补丁 `0002`：当上层页面完全覆盖刷新区域时，跳过被遮挡的
  另一张页面绘制；`OVER_*` 转场只画新页面，渲染量接近减半
- LVGL 与 `handheld-ui` 使用 `-O2` 编译（其余包仍为 `-Os`）
- 临时打开 `LV_USE_SYSMON` + perf monitor log（1s 一次），串口可看
  FPS / render / flush，调优完成后可关闭
- 应用切换保留滑屏，使用 `OVER_LEFT` / `OVER_RIGHT`，旧页面保持静止
- F1C100s 是 ARM926，全屏滑动仍是软件渲染；P0 优化后目标约
  30~45fps，不是 60fps

故障复盘见
[`drm-atomic-commit-eacces-not-master.md`](../troubleshooting/drm-atomic-commit-eacces-not-master.md)。

## 主界面

- 状态栏：时间、SD、WiFi 占位、USB 供电占位
- 4×2 应用网格
- Dock：设置、文件、时钟、关于
- 底部 Home Indicator
- 深色/浅色主题切换（返回桌面生效）
- 打开应用使用 `OVER_LEFT` / `OVER_RIGHT` 滑动动画

应用：

| 应用 | 说明 |
| --- | --- |
| 设置 | 主题、音量、亮度占位、WiFi 占位、电池占位、关于、退出 UI |
| 文件 | 浏览 `/mnt/sd`，显示文件名和大小 |
| 时钟 | 数字时间、日期，1 秒刷新 |
| 计算器 | 四则运算 |
| 关于 | 内核、内存、存储、主机名 |
| 音乐/照片/视频 | 首版为“功能开发中”占位 |

设置持久化到 `/root/.handheld-ui.conf`；时间保存到 `/root/.hwclock`，
没有 RTC 时用于开机恢复时间。

## 中文字体

- 使用 Noto Sans CJK SC 生成 16px、4bpp 子集
- `font_zh_16.c` 包含 UI 文案和常用字，共 1160 个字形
- 字体许可证：SIL OFL-1.1，见 `package/handheld-ui/src/LICENSE-OFL.txt`
- ASCII 范围 `0x20-0x7f` 一并包含，支持中英数字混排
- 图标/数字使用 Montserrat 28/14

## 构建

```sh
make liulianpi_defconfig
output/host/bin/host-make lvgl-reconfigure   # CMake/DRM 配置变化时
output/host/bin/host-make handheld-ui-rebuild
rm -f output/images/rootfs.* output/images/sysimage-*.img
output/host/bin/host-make -j$(nproc)
```

新增或修改 `package/lvgl/*.patch` 后，Buildroot 只在解压阶段应用补丁，
需要清理后重编 LVGL：

```sh
output/host/bin/host-make lvgl-dirclean
output/host/bin/host-make lvgl
output/host/bin/host-make handheld-ui-dirclean
output/host/bin/host-make handheld-ui
```

## 验证

### 构建产物

```sh
ls -l output/target/usr/bin/handheld-ui
ls -l output/images/rootfs.squashfs
```

2026-12-02 实测：

```text
handheld-ui       825064 B
rootfs.squashfs   3764224 B（7MiB 限制，余量 3575808 B）
```

rootfs 内属主仍为 `root/root`，NOR 布局未变。

### 目标机

烧录后自动进入主界面。串口调试：

```sh
/etc/init.d/S99ui stop      # 停止 UI，回到串口
/etc/init.d/S99ui start     # 重新启动 UI
```

预期：

- 主界面显示中文图标、状态栏、Dock
- 点击图标进入应用，返回按钮回桌面
- 设置中可切换主题、调音量
- 文件应用能列出 `/mnt/sd`
- 时钟每秒更新
- `kill -9 $(pidof handheld-ui)` 后 supervisor 自动重启
- UI 启动日志显示后端是 `drm` 还是 `fbdev`
- 串口每秒输出一行 sysmon 性能数据，例如：

  ```text
  sysmon: 32 FPS (refr_cnt: ... | redraw_cnt: ...), refr 31ms (render 24ms | flush 7ms), CPU ...%
  ```

  重点看 `FPS`、`render`、`flush`；`flush` 很大说明卡在 vblank 等待，
  `render` 很大说明仍是软件绘制瓶颈
- `ls -l /dev/dri/card0 /dev/input/event0`
- `dmesg | grep -iE "sun4i-drm|atomic|fb0"`
- 没有 `[Error] drmModeAtomicCommit failed` 或 `drmSetMaster failed` 日志

确认 DRM master 在 UI 自己的 fd 上：

```sh
mount -t debugfs none /sys/kernel/debug 2>/dev/null
cat /sys/kernel/debug/dri/0/clients
# 输出中 handheld-ui 行的 master 应为 y
```

## 已知限制

- WiFi、电池、背光亮度未接硬件，设置页显示“未接入”
- 媒体播放未集成到 UI；可以从串口执行 `/etc/init.d/S99ui stop` 后运行 `mp4play`
- 单页桌面，分页圆点/上滑手势后续加
- 文件应用只列目录，不打开文件
- 没有 RTC，时间依赖 `/root/.hwclock` 和手动设置
- 中文字体为 1160 字子集，少见的汉字可能显示为空
- DRM 全屏滑动仍受 ARM926 软件渲染限制；P0 优化后目标 30~45fps，
  不是 60fps
- DRM 初始化失败会自动回退 fbdev
- DRM master 是 per-fd 的，UI 不要再预打开 `card0`；否则 LVGL 的 atomic
  commit 会因非 master 返回 `-EACCES`
- 1024×600 下建议使用简单界面，避免全屏复杂动画

## 回滚

- 删除 `BR2_PACKAGE_HANDHELD_UI=y`，重新生成 rootfs
- 或保留包但删除 `/etc/init.d/S99ui`，恢复手工启动
- 需要旧 demo 时重新启用 `BR2_PACKAGE_LVGL_DEMO=y`

## 验证状态

- 2026-12-02：DRM atomic master 修复后实机 UI 正常
- 2026-12-02：遮挡裁剪 + `-O2` + FPS 日志已编译出镜像，待烧录对比帧率
