# LiuLianPi (F1C100s) 板级文档

本目录收录 LiuLianPi(F1C100s)板级的技术说明、构建烧录指南、故障复盘与变更记录,
用于后续维护、复盘和问题定位。

## 目录结构

| 路径 | 内容 |
| ---- | ---- |
| `boot/`             | 启动链路、Flash 分区布局、bootargs、preinit/overlay 机制 |
| `build/`            | 构建流程、产物校验清单、烧录方法 |
| `troubleshooting/`  | 故障复盘(现象 → 根因 → 证据 → 修复 → 验证) |
| `changes/`          | 变更记录,文件名格式 `YYYY-MM-DD-<主题>.md` |
| `package/handheld-ui/doc/` | `handheld-ui` 应用架构、流程、资源和调试文档 |

## 文档索引

- [启动流程与 NOR 分区布局](boot/boot-flow-and-flash-layout.md)
- [构建、校验与烧录](build/build-and-verify.md)
- [handheld-ui 应用技术文档](../../../package/handheld-ui/doc/README.md)
- [故障复盘:rootfs 属主错误导致系统以非 root 启动](troubleshooting/rootfs-uid1000-setuid-busybox.md)
- [故障复盘:sun4i-drm 不注册(panel compatible 无匹配)](troubleshooting/drm-not-binding-simple-panel-compatible.md)
- [故障复盘:DRM atomic commit 返回 -EACCES(master 在错误的 fd 上)](troubleshooting/drm-atomic-commit-eacces-not-master.md)
- [变更记录 2026-10-18:rootfs 属主修复 / 开机图 / simplefb / DRM 修复](changes/2026-10-18-rootfs-ownership-splash-simplefb.md)
- [变更记录 2026-11-04:cedrus 视频解码 bring-up](changes/2026-11-04-cedrus-video-bringup.md)
- [变更记录 2026-11-09:vdec_selftest 1024×600 tiled 裁剪修复](changes/2026-11-09-vdec-selftest-1024x600-tiled-crop.md)
- [变更记录 2026-11-09:suniv DEFE/frontend 显示修复](changes/2026-11-09-suniv-defe-frontend-display-fix.md)
- [变更记录 2026-11-10:mp4play 播放器与 AAC 音频](changes/2026-11-10-mp4play-aac-audio.md)
- [变更记录 2026-11-11:suniv codec 底噪、HP PA 控制与播放器修复](changes/2026-11-11-suniv-codec-hp-pa-noise.md)
- [变更记录 2026-11-14:mp4play 1080p/720p 转码与 buffer 覆盖](changes/2026-11-14-mp4play-1080p-720p-test.md)
- [变更记录 2026-11-14:SD 卡自动挂载](changes/2026-11-14-sdcard-auto-mount.md)
- [变更记录 2026-11-14:mp4play 按原始显示尺寸计算几何](changes/2026-11-14-mp4play-original-size-geometry.md)
- [变更记录 2026-12-02:GT911 电容触摸支持](changes/2026-12-02-gt911-touch.md)
- [变更记录 2026-12-02:集成 LVGL 9.6.0 与 lvgl-demo](changes/2026-12-02-lvgl.md)
- [变更记录 2026-12-02:掌上 UI 与开机自启动](changes/2026-12-02-handheld-ui.md)
- [变更记录 2026-12-03:移除界面内退出入口,supervisor 自愈](changes/2026-12-03-handheld-ui-no-exit.md)
- [变更记录 2026-12-03:HyperOS 4 柔光玻璃风格 UI](changes/2026-12-03-handheld-ui-hyperos4.md)
- [变更记录 2026-12-04:USB WiFi RTL8188ETV 支持](changes/2026-12-04-usb-wifi-rtl8188etv.md)
- [变更记录 2026-12-04:USB Host PE2/OTG 修复](changes/2026-12-04-usb-host-pe2-otg.md)
- [变更记录 2026-12-05:USB Host 控制器启动修复](changes/2026-12-05-usb-host-musb-start.md)
- [变更记录 2026-12-05:USB Host 交接清理与硬件状态诊断](changes/2026-12-05-usb-host-handoff.md)
- [变更记录 2026-12-05:USB 预插冷启动枚举诊断](changes/2026-12-05-usb-coldplug-diagnostics.md)
- [变更记录 2026-12-04:调试日志总开关](changes/2026-12-04-debug-log-switch.md)
- [变更记录 2026-12-12:handheld-ui 应用模块化](changes/2026-12-12-handheld-ui-app-modules.md)
- [变更记录 2026-12-12:视频应用、OSD 控制与 seek](changes/2026-12-12-video-player-osd-seek.md)
- [变更记录 2026-12-12:SD 卡文件浏览器](changes/2026-12-12-file-browser.md)
- [变更记录 2026-12-12:全局字体层级与布局统一](changes/2026-12-12-typography-unification.md)
- [变更记录 2026-12-12:音量改为 0..100 百分比](changes/2026-12-12-volume-percent.md)
- [变更记录 2026-12-12:首页移除顶部时钟/设备状态区域](changes/2026-12-12-home-remove-top-widget.md)
- [变更记录 2026-12-13:放大视频 OSD 按钮与触摸热区](changes/2026-12-13-video-osd-buttons.md)
- [变更记录 2026-12-13:首页图标长按拖动排序](changes/2026-12-13-home-icon-drag-order.md)
- [变更记录 2026-12-13:修复 seek 时 capture buffer 不足退出](changes/2026-12-13-seek-capture-buffer-shortfall.md)
- [变更记录 2026-12-14:视频音量改为左侧上下滑动](changes/2026-12-14-video-volume-gesture.md)
- [变更记录 2026-12-14:暂停状态下 seek 保持暂停](changes/2026-12-14-paused-seek.md)
- [变更记录 2026-12-14:音量手势增加 30px 触发阈值](changes/2026-12-14-volume-gesture-threshold.md)
- [变更记录 2026-12-15:视频 OSD 现代布局与软件亮度](changes/2026-12-15-modern-osd-layout.md)
- [变更记录 2026-12-15:OSD 文件名与播放结束行为](changes/2026-12-15-video-title-and-end-state.md)
- [变更记录 2026-12-15:音量/亮度调节改为独立 HUD overlay](changes/2026-12-15-gesture-hud-plane.md)
- [变更记录 2026-12-15:顶部 OSD 栏、底部重排与左右竖向调节 HUD](changes/2026-12-15-osd-topbar-side-hud.md)
- [变更记录 2026-12-15:修复顶部 OSD 不显示与底部 OSD 显示时手势失效](changes/2026-12-15-osd-alpha-plane-fix.md)
- [变更记录 2026-12-17:手机播放器式 OSD 点击交互与透明度调整](changes/2026-12-17-mobile-osd-interaction.md)
- [变更记录 2026-12-17:OSD 合并为单块全屏半透明层与圆弧连接](changes/2026-12-17-unified-osd-layer.md)
- [变更记录 2026-12-18:OSD 视觉重构为悬浮卡片与独立竖向胶囊](changes/2026-12-18-floating-osd-redesign.md)
- [变更记录 2026-12-18:OSD CPU 重绘性能优化（保留全屏单层 ARGB）](changes/2026-12-18-osd-cpu-redraw-opt.md)
- [变更记录 2026-12-18:播放器链路与会话复用性能优化](changes/2026-12-18-player-perf-session.md)
- [变更记录 2026-12-19:播放器微优化（几何预计算、内核 control helper、进度行拆分）](changes/2026-12-19-player-micro-opt.md)
- [变更记录 2026-12-19:修复 seek 后首帧乱码（跨段 DPB 时间戳重复）](changes/2026-12-19-fix-seek-timestamp.md)

## 维护约定

1. 修改板级配置(defconfig / DTS / 补丁)后,必须在 `changes/` 下按日期新增一条记录,
   写明动机、改动文件、影响、验证方法与回滚方式。
2. 疑难问题解决后在 `troubleshooting/` 下补一篇完整复盘。
3. 每次重新构建后,按 `build/build-and-verify.md` 中的“产物必查清单”检查镜像,
   尤其是**镜像内文件的属主必须是 root** 这一项(见故障复盘)。

- [2026-12-06：设置页 WiFi 扫描、连接与多网络保存](changes/2026-12-06-wifi-settings.md)
