# 变更记录 2026-12-03：HyperOS 4 柔光玻璃风格 UI

- 日期：2026-12-03
- 主题：将掌上 UI 从 iOS 扁平风切换为澎湃 OS 4 柔光玻璃风格
- 相关改动：
  - `package/handheld-ui/src/main.c`
  - `package/handheld-ui/src/ui_icons.h`
  - `package/handheld-ui/src/ui_images.h`
  - `package/handheld-ui/src/font_mi_16.c`
  - `package/handheld-ui/src/font_mi_22.c`
  - `package/handheld-ui/src/font_mi_28.c`
  - `package/handheld-ui/src/font_mi_48.c`
  - `package/handheld-ui/src/font_icon_22.c`
  - `package/handheld-ui/src/font_icon_44.c`
  - `package/handheld-ui/src/wallpaper_*.c`
  - `package/handheld-ui/src/img_app_*.c`
  - `package/handheld-ui/src/img_device_64.c`
  - `package/handheld-ui/handheld-ui.mk`
  - `package/lvgl/lv_conf.h`
  - `board/liulianpi/doc/images/hyperos-*.png`

## 目标与边界

- 视觉方向：HyperOS 4 的「Life Aesthetics / Soft Light Glass」：
  抽象分层壁纸、2.5D 应用图标、玻璃质感卡片、圆润大圆角、更粗的状态栏图标、
  更短的手势条、MiSans 字体。
- F1C100s 没有 GPU，**不做实时高斯模糊/折射/光场**。采用静态近似：
  - 首页壁纸预先合成玻璃小组件、Dock 和图标阴影
  - 应用页使用预渲染模糊壁纸背景 + 实色渐变玻璃卡片
  - 2.5D 图标使用预渲染 ARGB 位图，圆角和阴影不靠运行时模糊
- 目标帧率仍是 20~30fps，优先保证可交互性。

## 界面预览

> 以下为 LVGL host preview 生成的 1024×600 预览；实机颜色/亮度以面板为准。

![首页深色](../images/hyperos-home-dark.png)
![首页浅色](../images/hyperos-home-light.png)
![设置](../images/hyperos-settings-dark.png)
![文件](../images/hyperos-files-dark.png)
![时钟](../images/hyperos-clock-dark.png)
![计算器](../images/hyperos-calc-dark.png)

## 首页

- 预合成 1024×600 首页壁纸：
  - 抽象分层渐变背景
  - 左侧大时钟/日期玻璃卡片
  - 右侧设备状态玻璃卡片
  - Dock 玻璃面板 + 图标阴影
  - 页码胶囊和 100×4 手势条已烘焙进壁纸
- 大时钟：48px MiSans Light，显示 HH:MM、日期（12月3日 周四）和“北京时间”
- 设备状态：SD 卡、USB 供电、音量，点击进入设置
- 4×2 应用网格：96px 2.5D 图标，标签可点击
- Dock：4 个 64px 2.5D 图标，居中分布
- 状态栏：16px 时间 + 22px Material Symbols Rounded 图标，
  SD 卡挂载时主色高亮

## 2.5D 图标与壁纸

- 应用图标由 Material Symbols Rounded 字形 + Pillow 生成：
  - 纵向渐变、顶部高光、内边框、底部暗边
  - 96px 首页图标、64px Dock 图标
  - ARGB8888 保留圆角透明边缘
- 首页图标阴影与 Dock 阴影直接烘焙进壁纸，避免运行时阴影计算
- 壁纸/图标生成脚本：`output/assets/gen_assets.py`（构建产物目录，不进入 rootfs）
- 使用原创抽象壁纸，不直接使用小米版权壁纸或图标资源

## 应用页

- 统一使用预渲染的模糊壁纸背景（深/浅两套）
- 页面头部：40px 返回按钮 + 22px DemiBold 左对齐大标题
- 内容卡片：24px 圆角、纵向玻璃渐变、1px 高光边框
- 设置行左侧 32px 彩色圆角图标块，右侧 switch / 数值 / chevron

### 设置

- 顶部设备卡片：设备图标、LiuLianPi 掌上终端、F1C100s / 1024×600
- 分组：网络与连接、显示与亮度、声音与振动、系统
- 深色模式 switch、音量滑杆、亮度/WiFi/电池占位
- 删除旧的“退出界面”入口；退出仍只通过串口 `S99ui stop`

### 文件

- 搜索框、分类胶囊（全部/图片/视频/文档/音频）
- SD 卡存储卡片：容量、可用空间、使用进度条
- 文件夹优先排序，显示 32px 图标、名称和大小
- 搜索框和分类胶囊首版为视觉占位，暂未接输入法和过滤

### 时钟

- 大时间玻璃卡片：48px 时间、日期、北京时间
- 底部“世界时钟 / 闹钟”玻璃卡片
- 每秒刷新

### 计算器

- 独立显示卡片，48px MiSans 数字
- 数字键玻璃渐变，运算符橙色，等号主色，C 键深灰
- 4×4 布局，圆角 20px

### 关于

- 设备 hero 卡片 + 设备/系统信息分组
- 显示内核、图形库、内存、存储、主机名、版本
- 底部注明 MiSans 字体使用

### 占位页

- 2.5D 应用图标 + “功能开发中 / 敬请期待”

## 字体与图标

- 正文：MiSans Regular 16px
- 标题：MiSans DemiBold 22px
- 按键：MiSans Medium 28px
- 时钟/计算器数字：MiSans Light 48px
- UI 图标：Material Symbols Rounded 22/44px（FILL=1, wght=600）
- 应用图标字形：Material Symbols Rounded（PIL 高分辨率渲染后烘焙）
- MiSans 字体免费商用，但需注明使用；完整协议见
  `package/handheld-ui/src/LICENSE-MiSans.txt`
- Material Symbols 使用 Apache-2.0，见
  `package/handheld-ui/src/LICENSE-MaterialSymbols.txt`

## 性能与尺寸

- 保留 DRM/KMS 双缓冲、遮挡裁剪补丁、`-O2`、RGB565
- 不做实时模糊/折射；玻璃卡片为实色渐变，首页玻璃为预合成
- 壁纸/图标为静态资源，运行时只做位图 blit
- 构建产物：

  ```text
  handheld-ui       6285040 B
  rootfs.squashfs   4190208 B（7MiB 限制，余量 3149824 B）
  ```

- 旧 iOS 风格的 FontAwesome/Noto 字体已从构建中移除
- `LV_FONT_MONTSERRAT_16/28/48` 关闭，只保留默认 14px
- rootfs 仍有余量，但 UI 二进制明显变大（壁纸和 2.5D 图标资源）

## 验证

- 已用 LVGL host preview 生成 1024×600 深/浅色预览
- 目标镜像构建通过
- 实机需要重点验证：
  - 首页大时钟/设备状态/2.5D 图标/Dock
  - 深/浅主题切换后首页和应用页背景
  - 设置滑动/switch/音量滑杆，确认不再误触退出
  - 文件列表和存储卡片
  - 时钟、计算器、关于、占位页
  - 转场 FPS 和 DRM 无撕裂
- 如果全屏壁纸导致转场掉帧，可把应用页背景退化为纯色 tint（首页保留壁纸）

## 已知限制

- 没有实时模糊/折射/光场，只有静态柔光玻璃近似
- 本轮未做控制中心
- 文件搜索框/分类胶囊暂未接输入和过滤
- 关于页内容超过一屏，需要滚动
- 1024×600 下建议保持简洁；复杂动画仍受 ARM926 限制
