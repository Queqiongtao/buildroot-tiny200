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
  - `package/handheld-ui/src/ui_icons.h`
  - `package/handheld-ui/src/font_zh_16.c`
  - `package/handheld-ui/src/font_zh_20.c`
  - `package/handheld-ui/src/font_icon_20.c`
  - `package/handheld-ui/src/font_icon_28.c`
  - `package/handheld-ui/src/font_icon_44.c`
  - `package/handheld-ui/src/LICENSE-FontAwesome.txt`
  - `board/liulianpi/f1c100s/liulianpi_defconfig`

> 2026-12-03 已切换为澎湃 OS 4 柔光玻璃风格，见
> [HyperOS 4 风格 UI](2026-12-03-handheld-ui-hyperos4.md)。
> 以下 iOS 风格内容保留为历史记录。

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
- `ui-supervisor` 在 UI 任何退出后自动重启；只有 supervisor 收到
  `TERM/INT`（`/etc/init.d/S99ui stop`）时才停止
- 串口会打印 `ui-supervisor: handheld-ui exited rc=...`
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

## 界面与视觉

- 设计方向：iOS/iPadOS 扁平风格，深/浅双主题，不用阴影和模糊，用面层级与
  1px 分隔线做质感
- 颜色 token：
  - 深色：背景 `#0B0F1A`，卡片 `#1C1C1E`，次级面 `#2C2C2E`，分隔线 `#38383A`
  - 浅色：背景 `#F2F2F7`，卡片 `#FFFFFF`，次级面 `#E5E5EA`
  - 主色 `#0A84FF`；辅助文字 `#A1A1A6` / `#6C6C70`
- 布局：页面边距 20/24，行高 48~60，卡片圆角 18，Dock 圆角 28
- 状态栏：44px；左侧 16px 时间，右侧 20px SD/WiFi/USB/电池图标；
  SD 挂载时用主色高亮
- 首页：104px 应用图标 + 44px 图标字体，4×2 网格；Dock 不透明 + 1px
  边框，4 个 64px 图标均匀分布
- 导航栏：44px；40px 圆形返回按钮 + 20px 居中标题
- 设置/文件：iOS 分组 inset 列表，1px 分隔线，值右对齐，导航行带 chevron
- 时钟：48px 大数字卡片；计算器：48px 显示 + 数字/运算符/功能键分色
- 关于：96px 图标 + 设备/系统分组；占位页：大图标 + 标题 + 副文案
- 导航：从设置进入“关于”时，返回回到设置；从桌面进入的应用返回桌面
- 主题切换：设置页 switch 立即重建设置页生效，返回桌面时首页使用新主题

> 下图为 LVGL host preview 生成的 1024×600 预览，实机颜色/亮度以面板为准。

![主界面](../images/handheld-ui-home.png)
![设置](../images/handheld-ui-settings.png)
![计算器](../images/handheld-ui-calc.png)
![时钟](../images/handheld-ui-clock.png)

## 主界面

- 状态栏：时间 + SD/WiFi/USB/电池图标（WiFi、电池为占位）
- 4×2 应用网格，104px 图标，使用 FontAwesome 图标字体
- Dock：设置、文件、时钟、关于，64px 图标
- 底部 Home Indicator
- 深色/浅色主题；设置页 switch 切换后立即重建生效
- 打开应用使用 `OVER_LEFT` / `OVER_RIGHT` 滑动动画

应用：

| 应用 | 说明 |
| --- | --- |
| 设置 | 分组列表：深色模式 switch、音量滑杆、亮度/WiFi/电池占位、关于 |
| 文件 | 浏览 `/mnt/sd`，文件夹优先排序，显示图标、名称和大小 |
| 时钟 | 48px 数字时间、日期，1 秒刷新 |
| 计算器 | 四则运算，数字/运算符/功能键分色 |
| 关于 | 设备/系统分组，显示内核、内存、存储、主机名 |
| 音乐/照片/视频 | 首版为“功能开发中”占位 |

设置持久化到 `/root/.handheld-ui.conf`；时间保存到 `/root/.hwclock`，
没有 RTC 时用于开机恢复时间。

## 字体与图标

- 使用 Noto Sans CJK SC 生成 4bpp 子集：
  - `font_zh_16.c`：正文/文件名/动态内容，约 1181 个字形
  - `font_zh_20.c`：标题/空状态/设备名，只包含静态 UI 文案，约 98 个非 ASCII 字符
- 使用 FontAwesome 4.7 生成图标字体：
  - `font_icon_44.c`：首页应用图标
  - `font_icon_28.c`：Dock 图标
  - `font_icon_20.c`：状态栏、列表行、返回/chevron 等
- 启用 Montserrat 16/28/48：状态栏时间、数字、时钟/计算器大数字
- ASCII 范围 `0x20-0x7f` 一并包含，支持中英数字混排
- 字体许可证：Noto Sans CJK 与 FontAwesome 均为 SIL OFL-1.1，见
  `package/handheld-ui/src/LICENSE-OFL.txt` 和 `LICENSE-FontAwesome.txt`
- 字体由 `npx lv_font_conv` 生成，生成命令记录在各字体 C 文件头部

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

2026-12-03 实测：

```text
handheld-ui       1013488 B
rootfs.squashfs   3825664 B（7MiB 限制，余量 3514368 B）
```

rootfs 内属主仍为 `root/root`，NOR 布局未变。

### 目标机

烧录后自动进入主界面。串口调试：

```sh
/etc/init.d/S99ui stop      # 停止 UI，回到串口
/etc/init.d/S99ui start     # 重新启动 UI
```

预期：

- 主界面显示图标字体、状态栏图标、Dock
- 点击图标进入应用，返回按钮回桌面
- 设置页显示分组列表；深色模式 switch 切换后立即生效；音量滑杆可用
- 文件应用能列出 `/mnt/sd`，文件夹排在文件前面
- 从设置进入“关于”，返回应回到设置而不是桌面
- 时钟每秒更新，计算器按键配色正常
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
- 16px 中文字体为约 1181 字常用字子集；20px 标题只覆盖静态 UI 文案，
  SD 卡中的生僻文件名可能显示为空
- 关于页内容超过一屏，需要上下滚动
- WiFi、电池、亮度仍是 UI 占位，未接硬件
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
- 2026-12-03：界面视觉刷新完成，已用 LVGL host preview 生成 1024×600 预览
- 2026-12-03：移除界面内“退出界面”入口，修复底部滑动误触退出；
  supervisor 改为任何退出自动重启
