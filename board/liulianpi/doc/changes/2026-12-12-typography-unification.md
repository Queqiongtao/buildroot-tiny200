# 变更记录 2026-12-12：全局字体层级与布局统一

- 日期：2026-12-12
- 主题：以设置页为基准统一所有页面的字号和行高，修正文字大小不一致
- 关联包：`package/handheld-ui`

## 目标

- 设置页作为字号基准
- 页面标题、卡片标题、列表主名称、设置行统一
- 分组标题、行值、副标题统一
- 说明文字、文件大小、页脚统一
- 大数字和特殊控件单独保留
- 字号变化后重新计算行高、卡片高度和纵向位置

## 字号体系

| 角色 | 字号 | 用途 |
| --- | --- | --- |
| Display | 48 | 首页时间、时钟大时间、计算器结果 |
| Primary | 24 | 页面标题、卡片标题、列表主名称、设置行标题、应用名、按键 |
| Section/Secondary | 18 | 分组标题、行值、路径、文件副标题、WiFi 描述 |
| Caption | 16 | 说明文字、文件大小、页脚、空状态说明 |
| Icon | 22 / 44 | 状态栏和空状态图标 |

`src/ui_fonts.h` 增加语义化宏：

```c
#define FONT_DISPLAY (&ui_font_mi_48)
#define FONT_PRIMARY (&ui_font_mi_24)
#define FONT_SECTION (&ui_font_mi_18)
#define FONT_CAPTION (&ui_font_mi_16)
#define FONT_ACTION  (&ui_font_mi_18)
#define FONT_KEYPAD  (&ui_font_mi_24)
```

旧宏 `FONT_ZH`、`FONT_SETTINGS`、`FONT_TITLE`、`FONT_SMALL` 等保留为兼容别名；
计算器按键从 28px 改为 24px，28px 字体不再参与 UI。

## 页面调整

### 公共 UI

- `ui_section()` 分组标题 16 → 18
- `ui_row()` 行标题 18 → 24，行值保持 18
- `ui_settings_section()` / `ui_settings_row()` 继续作为标准
- 页面标题、空状态、状态栏保持不变

### 关于

- 分组标题 16 → 18
- 行标题 18 → 24
- 行高 52 → 64
- 两个分组高度 `4 × 52` → `4 × 64`
- 第二个分组和页脚整体下移，页面继续滚动

### WiFi

- 页面内标题、网络名、对话框标题 18 → 24
- 信号、加密信息、详情、状态保持 18
- 密钥提示 18 → 16
- AP 行说明从 y=26 调到 y=30，避免和 24px 网络名重叠
- 键盘保持 18px，属于输入控件例外

### 文件

- 文件名 18 → 24，行高 56 → 68
- 类型副标题、文件大小 18
- 路径栏保持 18
- SD 容量标题 18 → 24，容量值 18
- 新增 24px 文件名 fallback 字体，中文文件名继续可显示

### 视频列表

- 文件名 18 → 24，文件大小 16 → 18
- 名称/大小改为 y=6 / y=40，适配 72px 行距
- 文件名使用 24px fallback 字体
- 底部说明保持 16

### 调试日志

- 分组标题 16 → 18
- 行标题 18 → 24，行高 56 → 64
- 行说明 16

### 时钟

- 日期/时区保持 18
- “世界时钟”“闹钟”18 → 24
- “北京”“未设置”18
- 信息卡高度 96 → 104，重新分配两行文字位置

### 计算器

- 结果保持 48
- 按键 28 → 24
- 按键布局不变

### 首页 / 设置

- 首页已经是 48/24/18/16 体系，无需改布局
- 设置页保持不变，作为基准

## 验证

主机：

- `python3 package/handheld-ui/tools/check-app-layout.py`
- `python3 package/handheld-ui/tests/run-ui.py`
- `python3 package/handheld-ui/tests/run-backend.py`

临时 LVGL host 截图检查了：

- 设置页
- WiFi 列表和对话框
- 关于页上下滚动
- 时钟
- 计算器
- 调试日志
- 文件页根目录和子目录

检查项：行高、卡片高度、两行文字间距、长文件名省略、滚动区域。

构建结果：

- `handheld-ui` 8,775,580 B
- `mp4play` 132,728 B
- `rootfs.squashfs` 6,963,200 B
- 7MiB 余量 376,832 B

不使用 28px 字体后，handheld-ui 约减少 86KB。

## 已知例外

- 视频 OSD 是自绘点阵，时间仍为 20px，不参与 LVGL 字号体系
- WiFi 键盘 18px，属于输入控件
- 大数字 48px 为 Display 角色
- 文件/视频名称的 CJK fallback 为 18px；缺字时字形会略小于 24px 主字体

## 回滚

1. 恢复 `src/ui_fonts.h` 的字号别名
2. 恢复 `ui_common.c` 的 `ui_section` / `ui_row` 字号
3. 恢复各页面字号和行高
4. 重新构建 `handheld-ui` 和完整镜像
