# 11 应用模块架构

`handheld-ui` 采用“单 UI 进程 + 静态应用模块 + 按需能力引擎”的结构。
一个首页图标对应一个应用模块，但应用模块不是独立二进制；需要独占 DRM/ALSA
或长期后台运行的能力，才拆成独立进程。

## 分层

| 层 | 目录 | 职责 |
| --- | --- | --- |
| UI 壳 | `src/main.c`、`src/shell_home.c`、`src/ui_nav.c` | 初始化、首页、导航、返回栈 |
| UI Kit | `src/ui_common.c`、`src/ui_theme.c` | 卡片、状态栏、统一页面外壳、主题 |
| 应用模块 | `src/apps/<id>/` | 单个图标的页面、交互、启动策略 |
| 服务客户端 | `src/services/` 或根目录的 `wifi*.c` | 与非 UI 进程通信 |
| 平台 | `src/platform.c`、`src/config.c` | 控制台交接、时钟、配置持久化 |
| 能力引擎 | 独立 Buildroot 包（后续） | 投屏/视频/音乐等独占资源的部分 |

当前已完成 UI 壳、应用模块和视频 `APP_TAKEOVER` 接入；无线副屏和音乐
的引擎/服务会沿用同一套边界。

## 应用类型

```c
typedef enum {
    APP_PAGE,      /* 纯 LVGL 页面：设置、文件、时钟、计算器、关于 */
    APP_SERVICE,   /* 页面 + 后台服务：音乐（后续） */
    APP_TAKEOVER,  /* UI 退出，外部引擎全屏：视频、无线副屏（后续） */
} app_kind_t;
```

- `APP_PAGE`：`app_activate()` 直接打开页面。
- `APP_SERVICE`：页面保持，后台 daemon 继续运行；UI 通过服务客户端读取状态。
- `APP_TAKEOVER`：图标本身先打开应用页面（`arg == NULL`）；页面里的具体
  条目/动作带 `arg` 调用 `app_activate()` 时才写 session 请求，UI 退出释放
  DRM，由 supervisor 启动引擎；引擎退出后 UI 重启。当前“视频”已使用该路径：
  列表页 → `mp4play -o`、OSD 控制、暂停和 seek；播放结束后停留最后一帧，
  关闭播放器后通过返回标记直接回到视频列表。无线副屏后续复用同一 session。

## 应用契约

`src/app.h`：

```c
typedef struct app_ctx {
    struct ui_host *ui;
    struct music_client *music;
    struct session_client *session;
} app_ctx_t;

typedef struct app_desc {
    const char *id;
    const char *name;
    const lv_image_dsc_t *icon150;
    app_kind_t kind;
    lv_obj_t *(*create)(app_ctx_t *ctx);
} app_desc_t;
```

每个应用目录只暴露一个 descriptor：

```c
const app_desc_t app_about_desc = {
    .id = "about",
    .name = "关于",
    .icon150 = &img_app_about_150,
    .kind = APP_PAGE,
    .create = app_about_create,
};
```

页面函数签名统一为：

```c
static lv_obj_t *app_about_create(app_ctx_t *ctx);
```

不需要上下文的页面写 `(void)ctx;`。应用模块不直接引用 `main.c` 的静态变量，
也不引用其他应用。

## 注册表

`src/apps/registry.inc` 是唯一的应用顺序表：

```c
APP_ENTRY(settings)
APP_ENTRY(files)
APP_ENTRY(clock)
APP_ENTRY(calculator)
APP_ENTRY(about)
APP_ENTRY(music)
APP_ENTRY(photos)
APP_ENTRY(video)
```

`app_registry.c` 通过宏生成 descriptor 表；首页只使用
`app_count()` / `app_at()`，不包含具体页面函数。

删除一个应用：

1. 删除 `src/apps/<id>/`；
2. 从 `registry.inc` 删除一行；
3. 从 `handheld-ui.mk` 的 `HANDHELD_UI_SOURCES` 删除对应源文件；
4. 删除图标资源（如无其他应用使用）。

## 目录结构

```text
src/
├── main.c                 组合根：显示/输入/主循环
├── app.h                  app 契约
├── app_registry.c         descriptor 注册表
├── app_activate.c         页面/服务/接管策略
├── shell_home.c           首页（不属于图标）
├── ui_common.c/.h         共享控件与状态栏
├── ui_nav.c/.h            打开/返回/退出
├── ui_theme.c/.h          主题
├── config.c/.h            持久化设置
├── platform.c/.h          fbcon/时钟/退出标志
├── wifi_status.c/.h       WiFi 状态读取
├── audio_route.c/.h       音量/PA 路由
├── apps/
│   ├── registry.inc
│   ├── settings/          app_settings.c、app_logs.c、wifi-view.inc
│   ├── files/
│   ├── clock/
│   ├── calculator/
│   ├── about/
│   ├── music/
│   ├── photos/
│   └── video/
├── wifi.c/.h              WiFi IPC
├── wifi-manager.c         独立 WiFi 守护进程
├── click-sound.c/.h       按键音效
├── click-input.c/.h       点击/滑杆输入辅助
├── font_*.c
├── img_*.c
└── wallpaper_*.c
```

## 依赖规则

- `apps/*` 只能依赖 `app.h`、`ui_common.h`、`ui_theme.h`、`ui_nav.h`、
  `config.h`、平台/服务公共头；不得包含 `main.c` 或其他 app 的头。
- `ui_common`、`ui_nav`、`ui_theme` 不包含任何 app。
- `platform.c`、`config.c` 不依赖 LVGL 页面。
- 能力引擎不依赖 LVGL；通过公共 API/控制协议与 UI 通信。
- 目标是编译期静态模块，不引入 `.so` 插件。

## 后续：无线副屏的边界

无线副屏计划拆成：

```text
src/apps/wireless_display/     UI 入口/状态页（薄）
services/session_client.c      session 请求
src/rootfs/usr/bin/session-run 启动引擎、fbcon/printk 交接
package/wireless-display/      独立接收引擎（无 LVGL）
```

以后移植到其他平台时：

- 目标也有 LVGL：可复用 `apps/wireless_display` + `ui_common`/`ui_theme`；
- 目标没有 LVGL：只复用 `wireless-display` 引擎和 session/控制协议；
- 目标不是 Linux：复用引擎 core，重写 `platform/` 适配层。
