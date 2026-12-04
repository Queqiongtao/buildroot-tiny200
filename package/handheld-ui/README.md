# handheld-ui

LiuLianPi F1C100s 掌上终端的 LVGL 9 桌面，使用 1024×600 LCD、GT911 触摸、
DRM/KMS（失败回退 fbdev）和 evdev。设置、文件、时钟、计算器、关于等页面都在
同一个 `handheld-ui` 进程内。

详细架构、启动流程、UI 流程、资源生成和调试说明见：

- [应用技术文档](doc/README.md)

## 快速事实

| 项目 | 内容 |
| --- | --- |
| 构建系统 | Buildroot package |
| 包配置 | `BR2_PACKAGE_HANDHELD_UI` |
| 依赖 | `lvgl`、`tinyalsa`、`libdrm` |
| 目标二进制 | `/usr/bin/handheld-ui` |
| 启动脚本 | `/etc/init.d/S99ui` |
| 守护脚本 | `/usr/bin/ui-supervisor` |
| 显示 | `/dev/dri/card0`，失败回退 `/dev/fb0` |
| 输入 | `/dev/input/event0`（GT911） |
| 配置 | `/root/.handheld-ui.conf` |
| WiFi | RTL8188ETV / `wlan0` / `/etc/wpa_supplicant.conf` |
| 时间持久化 | `/root/.hwclock` |

## 构建

```sh
make handheld-ui
# 或完整镜像
make
```

## 运行与停止

```sh
/etc/init.d/S99ui start
/etc/init.d/S99ui stop
```

`ui-supervisor` 会在 UI 异常退出后自动重启；界面内没有退出入口。

## 源码结构

```text
src/
├── main.c            # 全部页面、导航、定时器和主循环
├── ui_icons.h        # Material Symbols 图标名/codepoint
├── ui_images.h       # 壁纸/图标 image descriptor 声明
├── font_*.c          # MiSans / Material Symbols 字体子集
├── wallpaper_*.c     # 首页/应用页壁纸
├── img_app_*_150.c   # 150px 应用图标
├── img_device_80.c   # 设置/关于页设备图标
├── img_shadow_150.c  # 首页图标软阴影
└── rootfs/           # S99ui 和 ui-supervisor
```
