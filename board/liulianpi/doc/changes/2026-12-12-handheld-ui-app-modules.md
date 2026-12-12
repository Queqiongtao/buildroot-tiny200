# 变更记录 2026-12-12：handheld-ui 应用模块化

- 日期：2026-12-12
- 主题：把 `handheld-ui` 从单文件 `main.c` 拆成“UI 壳 + 应用模块 +
  平台/配置/服务”，为无线副屏、音乐、视频的独立引擎预留边界
- 关联包：`package/handheld-ui`

## 目标

- 一个首页图标对应一个自包含应用目录 `src/apps/<id>/`
- 应用只依赖 `app.h`、UI Kit、平台/服务公共头，不依赖 `main.c` 内部变量
- 需要独占 DRM/ALSA 的能力可以走 `APP_TAKEOVER`，不把协议/解码塞进 UI
- 后续可单独剥离无线副屏引擎到其他目标平台

## 改动

### 1. 应用契约与注册表

新增：

- `src/app.h`：`app_desc_t`、`app_kind_t`、`app_ctx_t`
- `src/app_registry.c`：静态 descriptor 表；`app_count()`/`app_at()`/`app_find()`
- `src/app_activate.c`：页面打开/接管策略；`APP_TAKEOVER` 暂为占位
- `src/apps/registry.inc`：每个图标一行

应用目录：

```text
src/apps/
├── settings/   app_settings.c、app_logs.c、wifi-view.inc
├── files/
├── clock/
├── calculator/
├── about/
├── music/
├── photos/
└── video/
```

每个 app 只暴露一个 `app_<id>_desc`；页面函数统一为
`lv_obj_t *(*create)(app_ctx_t *ctx)`。

### 2. UI 壳拆分

新增：

- `src/shell_home.c/.h`：首页、3×2 分页、状态小组件
- `src/ui_nav.c/.h`：`ui_nav_open()`/`ui_nav_back()`/`ui_request_exit()`
- `src/ui_common.c/.h`：状态栏、卡片、`ui_std_screen()`、占位页
- `src/ui_theme.c/.h`：主题颜色与壁纸
- `src/ui_fonts.h`：字体声明和字号宏

`main.c` 现在只负责：

- 配置加载、显示/输入初始化
- LVGL/DRM/fbdev 选择
- 主循环和退出清理

### 3. 配置、平台与音频

新增：

- `src/config.c/.h`：主题、音量、按键音效、调试开关的持久化
- `src/platform.c/.h`：fbcon 交接、启动等待、时钟、退出标志
- `src/wifi_status.c/.h`：`wlan0` 状态/SD 状态辅助
- `src/audio_route.c/.h`：统一的 `tinymix` 音量/PA 设置

设置页改为通过 `config_*()`、`audio_route_set_volume()` 和
`click_sound_*()` 操作，不再引用 `main.c` 静态变量。

### 4. 设置/WiFi 视图

- `wifi-view.inc` 从 `src/` 移到 `src/apps/settings/`
- `wifi_open()` 从旧的 `app_open()` 改为 `ui_nav_open()`
- `app_settings_init()` 负责初始化 WiFi 字体，由 `main()` 在 `lv_init()` 后调用

### 5. 构建

`handheld-ui.mk` 增加新的源文件和 `-I$(@D)`；`HANDHELD_UI_SOURCES` 现在包含
应用模块、UI Kit、平台/配置/服务模块。

## 验证

### 构建

```sh
output/host/bin/host-make handheld-ui-dirclean handheld-ui
output/host/bin/host-make
```

结果：

- `handheld-ui` 8,857,472 B（未压缩目标二进制）
- `kernel.itb` 4,350,692 B
- `rootfs.squashfs` 6,987,776 B，仍小于 7MiB（余量 352,256 B，约 344KiB）
- `sysimage-nor.img` 16MiB 生成成功

### 主机测试

```sh
python3 package/handheld-ui/tools/check-app-layout.py
python3 package/handheld-ui/tests/run-ui.py
python3 package/handheld-ui/tests/run-backend.py
```

通过：

- `check-app-layout`：8 个 app 的目录、descriptor、mk 源文件和注册表一致

- WiFi 页面深浅主题、触摸反馈、密码显示/重试/取消、已存/开放网络、
- 40 次页面生命周期
- `test-sound-config`：主题/音量/按键音效/调试开关持久化

`test-sound-config.c` 已从 `#include "main.c"` 改为直接测试 `config.c`，
避免继续依赖 `main.c` 内部实现。

### 实机待验收

- 首页 8 个图标、两页分页、深浅主题
- 设置 → 关于 → 返回设置、设置 → 调试日志
- WiFi 扫描/连接回归
- 音量滑杆/按键音效
- 文件页、时钟、计算器
- 开机自启动和 `ui-supervisor` 自愈

## 已知限制

- 应用为编译期静态注册，没有动态插件
- 尚未提供按图标裁剪的 Kconfig；删除应用需要同步目录、`registry.inc`、
  `HANDHELD_UI_SOURCES` 和图标
- `APP_TAKEOVER` 只有策略入口，session/supervisor/引擎尚未接入
- 音乐/照片/视频仍是占位页
- `apps/` 的 `icon.png` 资源流水线尚未收进包内；图标仍由
  `output/assets/gen_assets.py` 生成

## 后续

1. 无线副屏：`apps/wireless_display` + `wireless-display` 独立引擎 +
   `session-run` + supervisor 接管
2. 音乐：`music-player` daemon + `services/music_client` + `apps/music`
3. 视频：`apps/video` 复用 session + `video-player`
4. 按图标 Kconfig 裁剪和引擎独立构建

## 回滚

1. 恢复 `package/handheld-ui/src/main.c` 和 `handheld-ui.mk` 到本变更前
2. 删除新增的 `app*.c/.h`、`ui_*`、`config*`、`platform*`、`shell_home*`、
   `wifi_status*`、`audio_route*`、`apps/` 目录
3. 恢复 `src/wifi-view.inc` 到 `src/`（如果使用旧测试）
4. `output/host/bin/host-make handheld-ui-dirclean handheld-ui`
