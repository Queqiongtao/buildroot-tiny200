# 01 整体架构

## 目标与约束

`handheld-ui` 是运行在 Allwinner F1C100s（ARM926，无 GPU）上的 LVGL 桌面。
设计目标是：

- 1024×600 分辨率下保持可读性和触摸可操作性
- 20~30fps 的交互目标
- 深色/浅色主题
- 首页大时钟/设备状态、3×2 横向分页应用网格
- 不使用实时高斯模糊、折射或光场
- 所有资源静态化，运行时只做位图绘制和 alpha 混合

因此玻璃效果采用“预合成 + 实色渐变卡片”的近似方式：

- 首页壁纸预先合成玻璃小组件和手势条
- 应用页使用预渲染的模糊壁纸背景
- 应用卡片使用纵向渐变和 1px 高光边框
- 图标使用预生成 ARGB 位图和独立软阴影小图

## 包结构

```text
package/handheld-ui/
├── Config.in
├── handheld-ui.mk
├── handheld-ui.hash
├── README.md
├── doc/                 # 本文档
└── src/
    ├── main.c
    ├── ui_icons.h
    ├── ui_images.h
    ├── font_*.c
    ├── wallpaper_*.c
    ├── img_app_*_150.c
    ├── img_device_80.c
    ├── img_shadow_150.c
    └── rootfs/
        ├── etc/init.d/S99ui
        └── usr/bin/ui-supervisor
```

`handheld-ui.mk` 使用 Buildroot `generic-package`，`HANDHELD_UI_SITE` 指向
`package/handheld-ui/src`，所以 `doc/` 不会进入构建目录或 rootfs。

依赖：

```text
lvgl
tinyalsa
libdrm
```

链接参数包含：

```text
-llvgl -ldrm -lstdc++ -lm -lpthread
```

构建时使用 `-O2 -ffunction-sections -fdata-sections`，链接时使用
`--gc-sections`。

## 组件关系

```mermaid
flowchart TD
    INIT["init"] --> S99["/etc/init.d/S99ui"]
    S99 --> SUP["ui-supervisor (shell)"]
    SUP --> UI["handheld-ui (C + LVGL)"]

    UI --> LVGL["LVGL 9.6"]
    LVGL --> DRM["DRM/KMS /dev/dri/card0"]
    LVGL --> FB["fbdev /dev/fb0 (fallback)"]
    LVGL --> INPUT["evdev /dev/input/event0 (GT911)"]

    UI --> CONF["/root/.handheld-ui.conf"]
    UI --> HWC["/root/.hwclock"]
    UI --> TINY["tinymix (volume)"]
    UI --> SD["/mnt/sd (files page)"]
    UI --> WLAN["wlan0 sysfs / iw"]
    WLAN --> WPA["wpa_supplicant + udhcpc"]
    WPA --> WDRV["r8188eu + rtl8188eufw.bin"]
```

同一份 Mermaid 源码见 [diagrams/architecture.mmd](diagrams/architecture.mmd)。

WiFi 由 `S98wifi` 独立启动：`r8188eu` staging 模块加载固件，`wpa_supplicant`
负责关联，`udhcpc` 获取 DHCP。UI 只读取 `wlan0` 的 sysfs 和 `iw` 输出，不直接
管理连接。

## 进程与线程模型

- `ui-supervisor` 是一个 shell 进程，只负责启动和重启 `/usr/bin/handheld-ui`
- `handheld-ui` 是单进程应用
- LVGL 主循环在同一个线程中完成输入、定时器、布局、绘制和提交
- 没有工作线程、没有异步 UI 任务队列
- 所有页面生命周期和定时器都在主线程中管理

这种模型简单、内存占用低，但要求每个回调都尽量短。文件列表读取、
`statvfs`、`uname` 等操作都在页面创建时同步执行；文件数量上限为 200。

## 显示与输入

### 显示

`main()` 的初始化顺序：

1. `lv_linux_drm_create()`
2. `lv_linux_drm_set_file("/dev/dri/card0")`
3. 如果 DRM 失败，删除 display，等待 `/dev/fb0`
4. `lv_linux_fbdev_create()` + `lv_linux_fbdev_set_file("/dev/fb0")`
5. 使用 `fbcon_set_bind(0)` 解绑 framebuffer console
6. 退出时 `fbcon_set_bind(1)` 恢复

显示缓冲区和刷新由 LVGL 的 Linux DRM/fbdev driver 管理。UI 不做直接
framebuffer 写入。

### 输入

- `lv_evdev_create(LV_INDEV_TYPE_POINTER, "/dev/input/event0")`
- GT911 通过 evdev 上报触摸坐标
- 启动时等待 `/dev/input/event0` 最多 3 秒
- 触摸驱动细节见
  [GT911 触摸接入](../../../board/liulianpi/doc/changes/2026-12-02-gt911-touch.md)

## UI 组合方式

所有页面都是 `lv_obj_t *` screen：

- 首页：`home_create()`
- 应用页统一外壳：`ui_std_screen(title, &content)`
- 页面切换：`lv_screen_load_anim()`
- 返回：`back_click_cb()` 从 `nav_stack` 弹栈，否则重新创建首页

`ui_std_screen()` 负责：

- 应用页背景图
- 状态栏
- 左上角返回按钮
- 页面标题
- 可滚动内容容器（`CONTENT_Y=112`，高度 488）
- 底部手势条

应用页不是独立进程，也不是独立二进制；设置、文件、时钟、计算器、关于、
音乐、照片、视频都是 `main.c` 中的 `*_create()` 函数。

## 资源模型

字体、壁纸和图标都以 C 数组形式编译进 `/usr/bin/handheld-ui`：

- `font_mi_*.c`：MiSans 字体子集
- `font_icon_*.c`：Material Symbols 图标字体
- `wallpaper_home_*.c`：1024×600 RGB565 首页壁纸
- `wallpaper_app_*.c`：1024×600 RGB565 应用页背景
- `img_app_*_150.c`：150×150 ARGB8888 应用图标
- `img_device_80.c`：80×80 ARGB8888 设备图标
- `img_shadow_150.c`：150×24 ARGB8888 图标阴影

运行时没有外部主题包或图片目录。配置文件只保存主题和音量。

## 关键常量

定义在 `main.c` 顶部：

| 常量 | 值 | 说明 |
| --- | --- | --- |
| `SCREEN_W` | 1024 | 屏幕宽 |
| `SCREEN_H` | 600 | 屏幕高 |
| `STATUS_H` | 40 | 状态栏高度 |
| `CONTENT_Y` | 112 | 应用页内容起点 |
| `CONTENT_H` | 488 | 应用页内容高度 |
| `CARD_RADIUS` | 24 | 玻璃卡片圆角 |

首页布局：

| 元素 | 位置/尺寸 |
| --- | --- |
| 左侧时钟小组件 | `(24, 48, 600, 90)` |
| 右侧设备小组件 | `(640, 48, 360, 90)` |
| 图标分页区 | `(0, 154, 1024, 386)` |
| 图标 | 150×150 |
| 图标列 x | `129 / 437 / 745` |
| 两行 y | `0 / 200`（相对于 tileview） |
| 应用名 | MiSans DemiBold 24px |
| 页码点 | `y=556` |
| 手势条 | `(462, 590, 100, 4)` |

## 代码地图

| 函数/符号 | 作用 |
| --- | --- |
| `main()` | 配置加载、显示/输入初始化、首页创建、主循环 |
| `config_load()` / `config_save()` | `/root/.handheld-ui.conf` 读写 |
| `time_load()` / `time_save()` | `/root/.hwclock` 读写 |
| `fbcon_set_bind()` | 解绑/恢复 framebuffer console |
| `ui_statusbar()` | 状态栏、时间、SD/WiFi/USB/电池图标 |
| `ui_glass_card()` | 应用页玻璃卡片 |
| `ui_row()` | 设置/关于页标准行 |
| `ui_std_screen()` | 应用页统一外壳 |
| `app_open()` | 打开应用并入栈 |
| `back_click_cb()` | 返回或回首页 |
| `home_create()` | 首页 |
| `home_page_fill()` | 单页 3×2 图标填充 |
| `settings_create()` | 设置页 |
| `files_create()` | 文件页 |
| `clock_create()` | 时钟页 |
| `calc_create()` | 计算器 |
| `about_create()` | 关于页 |
| `placeholder_create()` | 音乐/照片/视频占位页 |

## 扩展点

- 新增页面：见 [07-adding-a-page.md](07-adding-a-page.md)
- 新增图标/壁纸：见 [04-assets-and-fonts.md](04-assets-and-fonts.md)
- 调整首页布局：优先改 `main.c` 中的布局常量和 `home_page_fill()`
- 调整应用页样式：优先改 `ui_std_screen()`、`ui_glass_card()`、`ui_row()`
- 调整主题色：改 `theme_*()` 系列函数

## 设计取舍

- 首页玻璃和手势条烘焙进壁纸，减少运行时半透明合成
- 应用页使用不透明渐变卡片，避免大面积 alpha
- 图标全部 ARGB8888，换取圆角和阴影质量，代价是滑动时内存带宽较高
- 不做实时模糊；视觉上的“玻璃”是静态近似
- 不引入多进程/多线程，降低内存和调试复杂度
