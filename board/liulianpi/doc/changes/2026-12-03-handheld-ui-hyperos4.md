# 变更记录 2026-12-03：HyperOS 4 柔光玻璃风格 UI

- 日期：2026-12-03
  - 应用技术文档：`package/handheld-ui/doc/README.md`
- 主题：将掌上 UI 从 iOS 扁平风切换为澎湃 OS 4 柔光玻璃风格
- 相关改动：
  - `package/handheld-ui/src/main.c`
  - `package/handheld-ui/src/ui_icons.h`
  - `package/handheld-ui/src/ui_images.h`
  - `package/handheld-ui/src/font_mi_16.c`
  - `package/handheld-ui/src/font_mi_18.c`
  - `package/handheld-ui/src/font_mi_24.c`
  - `package/handheld-ui/src/font_mi_28.c`
  - `package/handheld-ui/src/font_mi_48.c`
  - `package/handheld-ui/src/font_icon_22.c`
  - `package/handheld-ui/src/font_icon_44.c`
  - `package/handheld-ui/src/wallpaper_*.c`
  - `package/handheld-ui/src/img_app_*_150.c`
  - `package/handheld-ui/src/img_device_80.c`
  - `package/handheld-ui/src/img_shadow_150.c`
  - `package/handheld-ui/handheld-ui.mk`
  - `package/lvgl/lv_conf.h`
  - `package/handheld-ui/doc/images/hyperos-*.png`

## 目标与边界

- 视觉方向：HyperOS 4 的「Life Aesthetics / Soft Light Glass」：
  抽象分层壁纸、2.5D 应用图标、玻璃质感卡片、圆润大圆角、更粗的状态栏图标、
  更短的手势条、MiSans 字体。
- F1C100s 没有 GPU，**不做实时高斯模糊/折射/光场**。采用静态近似：
  - 首页壁纸预先合成玻璃小组件和手势条
  - 应用页使用预渲染模糊壁纸背景 + 实色渐变玻璃卡片
  - 2.5D 图标使用预渲染 ARGB 位图，圆角不靠运行时模糊
  - 图标阴影使用可复用的软阴影小图，随图标一起移动
- 目标帧率仍是 20~30fps，优先保证可交互性。

## 界面预览

> 以下为 LVGL host preview 生成的 1024×600 预览；实机颜色/亮度以面板为准。

![首页深色](../../../../package/handheld-ui/doc/images/hyperos-home-dark.png)
![首页第二页](../../../../package/handheld-ui/doc/images/hyperos-home-page2-dark.png)
![首页浅色](../../../../package/handheld-ui/doc/images/hyperos-home-light.png)
![设置深色](../../../../package/handheld-ui/doc/images/hyperos-settings-dark.png)
![设置浅色](../../../../package/handheld-ui/doc/images/hyperos-settings-light.png)
![文件](../../../../package/handheld-ui/doc/images/hyperos-files-dark.png)
![时钟](../../../../package/handheld-ui/doc/images/hyperos-clock-dark.png)
![计算器](../../../../package/handheld-ui/doc/images/hyperos-calc-dark.png)

## 首页

- 预合成 1024×600 首页壁纸：
  - 抽象分层渐变背景
  - 左侧 600×90 大时钟/日期玻璃卡片
  - 右侧 360×90 设备状态玻璃卡片
  - 100×4 手势条烘焙进壁纸
  - 页码点和图标阴影不烘焙，运行时跟随页面/图标绘制
  - 不保留底部 Dock，4 个 Dock 图标已移除
- 大时钟：48px MiSans Light，显示 HH:MM、18px 日期和 16px“北京时间”
- 设备状态：SD 卡、USB 供电、音量三行 18px 文本，点击进入设置
- 首页图标区：`lv_tileview` 横向分页，3 列 × 2 行，每页最多 6 个应用
  - 第 1 页 6 个，第 2 页 2 个；顶部小组件固定不动
  - 图标区 y=154、高 386，行距 200
  - 150px 2.5D 图标，24px MiSans DemiBold 应用名，图标和标签都可点击
  - 拖动图标区左右滑动，松手自动吸附；页码点跟随当前页变化
- 页码点位于 y=556，手势条位于 y=590，底部不再有 Dock 图标
- 状态栏：18px 时间 + 22px Material Symbols Rounded 图标，
  SD 卡挂载时主色高亮

## 2.5D 图标与壁纸

- 应用图标由 Pillow 分层绘制，不再只用单个 Material 字形：
  - 设置：齿轮 + 金属内环
  - 文件：前后文件夹 + 露出的纸张和文字线
  - 时钟：白色表盘 + 表圈/刻度 + 橙色指针
  - 计算器：白色机身 + 绿色显示条 + 3×3 按键
  - 关于：白色信息圆盘 + 双层圆环 + 青色 i
  - 音乐：双音符 + 连梁 + 高光
  - 照片：白色相框 + 天空/太阳/双层山体
  - 视频：摄像机机身 + 紫色镜头 + 红色录制点
  - squircle 超椭圆外形，接近 HyperOS 图标轮廓
  - 6× 超采样后 LANCZOS 缩放，边缘更干净
  - 纵向渐变、顶部柔光、1px 内高光边框、底部内阴影
  - 前景使用白色/浅色分层、局部彩色点缀和紧致柔和投影
  - 移除旧的底部 `arc`，不再出现左右黑色圆弧线
  - 150px 首页图标、80px 设备图标
  - ARGB8888 保留 squircle 透明边缘
- 首页图标阴影使用 150×24 的 ARGB 软阴影小图，与图标同层移动
- 壁纸/图标生成脚本：`output/assets/gen_assets.py`（构建产物目录，不进入 rootfs）
- 使用原创抽象壁纸，不直接使用小米版权壁纸或图标资源

## 应用页

- 统一使用预渲染的模糊壁纸背景（深/浅两套）
- 页面头部：40px 返回按钮 + 24px DemiBold 左对齐大标题
- 内容卡片：24px 圆角、纵向玻璃渐变、1px 高光边框
- 设置行左侧 32px 彩色圆角图标块，右侧 switch / 数值 / chevron

### 设置

- 顶部设备卡片：80px 设备图标、LiuLianPi 掌上终端、F1C100s / 1024×600
- 分组标题 16px，设置行/数值 18px
- 分组：网络与连接、显示与亮度、声音与振动、系统
- 深色模式 switch、音量滑杆、亮度/WiFi/电池占位
- 删除旧的“退出界面”入口；退出仍只通过串口 `S99ui stop`

### 文件

- 搜索框、分类胶囊（全部/图片/视频/文档/音频）
- SD 卡存储卡片：容量、可用空间、使用进度条
- 文件夹优先排序，显示 32px 图标、18px 名称和大小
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

- 辅助文字：MiSans Regular 16px
- 正文/设置行/文件名：MiSans Regular 18px
- 首页应用名：MiSans DemiBold 24px
- 页面标题：MiSans DemiBold 24px
- 按键：MiSans Medium 28px
- 时钟/计算器数字：MiSans Light 48px
- UI 图标：Material Symbols Rounded 22/44px（FILL=1, wght=600）
- 应用图标：Pillow 分层绘制；设备图标和 UI 图标使用 Material Symbols Rounded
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
  handheld-ui       6498032 B
  rootfs.squashfs   4124672 B（7MiB 限制，余量 3215360 B）
  ```

- 旧 iOS 风格的 FontAwesome/Noto 字体已从构建中移除
- `LV_FONT_MONTSERRAT_16/28/48` 关闭，只保留默认 14px
- MiSans 16px 子集从 1193 字缩减到实际 UI 字符；保留 16/18/24px，移除 20/22px
- 首页 150px ARGB 图标和软阴影是主要体积增量，rootfs 仍有约 3.0MiB 余量
- 移除 72px Dock 图标和 `img_shadow_72` 后，二进制和 rootfs 略有缩小

## 验证

- 已用 LVGL host preview 生成 1024×600 深/浅色预览，包含首页第二页
- 目标镜像构建通过
- 实机需要重点验证：
  - 首页大时钟/设备状态/150px 2.5D 图标
  - 图标区左右滑动是否顺滑、页码点是否跟随、图标点击是否正常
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
- 第 2 页只有 2 个应用，留白较多；后续新增应用会继续填入
- 150px ARGB 图标和分页滑动对 ARM926 压力较大，实机需用 sysmon 确认 FPS
- 1024×600 下建议保持简洁；复杂动画仍受 ARM926 限制
