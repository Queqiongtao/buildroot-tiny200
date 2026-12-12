# 04 资源与字体

`handheld-ui` 不在运行时读取主题包或图片目录。字体、壁纸和图标全部编译进
`/usr/bin/handheld-ui`，运行时只做位图绘制和 alpha 混合。

## 字体

| 角色 | 字体 | 大小 | 文件 |
| --- | --- | --- | --- |
| Caption：说明、文件大小、页脚 | MiSans Regular | 16px | `font_mi_16.c` |
| Section/Secondary：分组标题、行值、路径、副标题 | MiSans Regular | 18px | `font_mi_18.c` |
| Primary：页面标题、卡片标题、设置行、文件名、应用名、按键 | MiSans DemiBold | 24px | `font_mi_24.c` |
| Display：大时钟、计算器结果 | MiSans Light | 48px | `font_mi_48.c` |
| 状态栏/行内图标 | Material Symbols Rounded | 22px | `font_icon_22.c` |
| 空状态大图标 | Material Symbols Rounded | 44px | `font_icon_44.c` |

字体声明和字号宏定义在 `ui_fonts.h`：

```c
#define FONT_DISPLAY (&ui_font_mi_48)
#define FONT_PRIMARY (&ui_font_mi_24)
#define FONT_SECTION (&ui_font_mi_18)
#define FONT_CAPTION (&ui_font_mi_16)
#define FONT_ACTION  (&ui_font_mi_18)
#define FONT_KEYPAD  (&ui_font_mi_24)

/* Compatibility aliases */
#define FONT_SMALL FONT_CAPTION
#define FONT_ZH    FONT_SECTION
#define FONT_APP   FONT_PRIMARY
#define FONT_TITLE FONT_PRIMARY
#define FONT_KEY   FONT_KEYPAD
#define FONT_NUM   FONT_DISPLAY
```

### 字体子集

- MiSans 字体通过 `lv_font_conv` 生成 4bpp LVGL 字体
- 28px 字体不再是 UI 字号体系的一部分，计算器按键使用 24px
- 包含 ASCII `0x20–0x7F`
- 中文字符来自实际 UI 字符串集合
- 不为未使用的汉字保留字形，控制二进制体积
- 字体源文件在 `output/assets/fonts/`，C 数组在 `src/`

重新生成字体时，需要保证 `ui_symbols` 覆盖所有应用源码中的非 ASCII 字符。
`tools/gen-wifi-fonts.py` 会扫描 `src/` 下的 `.c`/`.h`/`.inc`（排除生成资源）
并去重。

### 许可证

- MiSans：免费商用，但需注明“本产品使用小米 MiSans 字体，版权归小米公司所有”；
  不能单独再分发字体文件
- Material Symbols：Apache-2.0
- 完整文本见 `src/LICENSE-MiSans.txt`、`src/LICENSE-MaterialSymbols.txt`

## 壁纸

### 首页壁纸

- 尺寸：1024×600
- 格式：RGB565 little-endian
- 深/浅两套：
  - `wallpaper_home_dark.c`
  - `wallpaper_home_light.c`
- 预合成内容：
  - 左侧 600×90 玻璃时钟卡片
  - 右侧 360×90 玻璃设备状态卡片
  - 100×4 手势条
  - 抽象分层渐变背景
- 不烘焙：
  - 图标阴影（运行时独立小图）
  - 页码点（运行时对象）
  - Dock（已移除）

首页小组件位置必须与 `shell_home.c` 保持一致：

| 元素 | 位置/尺寸 |
| --- | --- |
| 左侧时钟卡片 | `(24, 48, 600, 90)` |
| 右侧设备卡片 | `(640, 48, 360, 90)` |
| 手势条 | `(462, 590, 100, 4)` |

### 应用页背景

- 尺寸：1024×600
- 格式：RGB565
- 深/浅两套：
  - `wallpaper_app_dark.c`
  - `wallpaper_app_light.c`
- 由同一套抽象背景预模糊后压暗/提亮，作为应用页统一背景
- 应用卡片本身是不透明纵向渐变，不依赖实时模糊

## 应用图标

### 尺寸与格式

| 资源 | 尺寸 | 格式 |
| --- | --- | --- |
| 首页应用图标 | 150×150 | ARGB8888 |
| 设备图标 | 80×80 | ARGB8888 |
| 首页图标阴影 | 150×24 | ARGB8888 |

- ARGB8888 保留 squircle 透明边缘
- 首页图标阴影是独立小图，跟随 tile 移动
- 图标文件命名：`img_app_<name>_150.c`
- 图片 descriptor 声明在 `src/ui_images.h`

### 外形与绘制

- 外形：squircle 超椭圆，指数约 4.2
- 超采样：6× 后 LANCZOS 缩放到目标尺寸
- 背景：纵向渐变 + 顶部柔光 + 斜向玻璃带 + 底部内阴影
- 内边框：1px，顶部较亮、底部较淡
- 前景阴影：紧致、低透明度，避免“贴纸感”
- 前景图形为原创简化插画，不直接使用小米版权资源

### 当前 8 个应用图标

| 应用 | 前景内容 |
| --- | --- |
| 设置 | 齿轮 + 金属内环 |
| 文件 | 前后文件夹 + 露出的纸张和文字线 |
| 时钟 | 白色表盘 + 表圈/刻度 + 橙色指针 |
| 计算器 | 白色机身 + 绿色显示条 + 3×3 按键 |
| 关于 | 白色信息圆盘 + 双层圆环 + 青色 i |
| 音乐 | 双音符 + 连梁 + 高光 |
| 照片 | 白色相框 + 天空/太阳/双层山体 |
| 视频 | 摄像机机身 + 紫色镜头 + 红色录制点 |

设备图标仍使用 Material Symbols 字形，但共享同一套背景、内边框和阴影逻辑。

### 颜色

每个应用在 `gen_assets.py` 的 `APPS` 表中定义两个渐变色：

```python
APPS = {
    'settings': (0xe8b8, (142, 142, 150), (82, 82, 88)),
    'files':    (0xe2c7, (74, 158, 255), (28, 105, 226)),
    ...
}
```

第一个字段是 Material codepoint，供设备图标或备用字形使用；应用图标实际前景由
`FOREGROUNDS` 中的绘制函数决定。

## 资源生成流程

```mermaid
flowchart LR
    FONTS["output/assets/fonts<br/>MiSans / Material Symbols"] --> CONV["lv_font_conv"]
    CONV --> FC["src/font_*.c"]

    SCRIPT["output/assets/gen_assets.py"] --> GEN["Pillow + numpy"]
    GEN --> WC["src/wallpaper_*.c"]
    GEN --> IC["src/img_app_*_150.c"]
    GEN --> DEV["src/img_device_80.c"]
    GEN --> SH["src/img_shadow_150.c"]

    FC --> BUILD["handheld-ui build"]
    WC --> BUILD
    IC --> BUILD
    DEV --> BUILD
    SH --> BUILD
    BUILD --> BIN["/usr/bin/handheld-ui"]
```

同一份源码见 [diagrams/asset-pipeline.mmd](diagrams/asset-pipeline.mmd)。

### 当前生成脚本位置

```text
output/assets/gen_assets.py
```

注意：该脚本目前在构建产物目录，不在 `package/handheld-ui` 内。它依赖：

```text
output/assets/fonts/MaterialSymbolsRounded-App.ttf
output/assets/fonts/MiSans-*.ttf
```

生成后会直接覆盖 `package/handheld-ui/src/` 下的壁纸和图标 C 文件。

运行：

```sh
python3 output/assets/gen_assets.py
```

然后重新构建：

```sh
make handheld-ui
```

### 生成脚本职责

- `soft_bg()`：抽象分层渐变背景
- `glass_panel()`：预合成玻璃卡片/手势条
- `icon_tile()`：squircle 背景、前景、阴影、内边框
- `fg_*()`：8 个应用的分层前景
- `write_c_image()`：RGB565 C 数组
- `write_c_image_argb()`：ARGB8888 C 数组

### 新增/修改图标

1. 在 `APPS` 中确认应用名称和渐变色
2. 在 `FOREGROUNDS` 中增加/修改绘制函数
3. 运行生成脚本
4. 更新 `src/ui_images.h`
5. 更新 `handheld-ui.mk` 的 `HANDHELD_UI_IMAGES`
6. 在 `src/apps/registry.inc` 增加 `APP_ENTRY(<id>)`，并在对应
   `apps/<id>/` 中添加 descriptor
7. 构建并检查首页深/浅色

## 体积与性能

- 壁纸：1024×600×2 = 1,228,800 B/张（未压缩）
- 150×150 ARGB 图标：90,000 B/个（未压缩）
- 80×80 ARGB 设备图标：25,600 B
- 150×24 ARGB 阴影：14,400 B
- 所有资源编译进 `handheld-ui`，squashfs 压缩后镜像约 4.1MB
- 首页滑动时 6 个 150px ARGB 图标同时重绘，是主要内存带宽开销
- 资源尺寸变化后应重新检查 7MiB rootfs 限制和 sysmon FPS

## 相关文件

- `src/ui_images.h`
- `src/font_*.c`
- `src/wallpaper_*.c`
- `src/img_*.c`
- `handheld-ui.mk`
- `output/assets/gen_assets.py`（当前不在包内）

## WiFi 字体

`tools/gen-wifi-fonts.py --converter /path/to/lv_font_conv.js` 可重建静态文字子集及
18px 2bpp CJK 回退字体。字体源在 `output/assets/fonts`，保留现有 MiSans 授权。
`font_cjk_a.c` → `font_cjk_b.c` 串联，各自 bitmap 小于 1MiB，兼容
`LV_FONT_FMT_TXT_LARGE=0` 的 20bit 偏移。密码键盘回退到 Montserrat 14，显示 LVGL 符号。
脚本检查单字体 bitmap 大小；新增字形后必须重新检查镜像分区余量。
