# 07 新增应用/页面

`handheld-ui` 没有动态插件机制。每个首页图标是一个编译期应用模块，放在
`src/apps/<id>/`，通过 `app_desc_t` 注册到静态注册表。应用模块不是独立
二进制；需要独占 DRM/ALSA 或后台运行的能力，才拆成独立引擎进程。

完整分层和依赖规则见 [11-app-architecture.md](11-app-architecture.md)。

## 1. 创建应用目录

以 `foo` 为例：

```text
src/apps/foo/
├── app_foo.c
├── app_foo.h
└── icon.png          # 可选，资源生成脚本使用
```

`app_foo.h`：

```c
#ifndef HANDHELD_APP_FOO_H
#define HANDHELD_APP_FOO_H

#include "app.h"

extern const app_desc_t app_foo_desc;

#endif
```

## 2. 写页面和 descriptor

```c
#include "app.h"
#include "ui_common.h"
#include "ui_theme.h"

static lv_obj_t *app_foo_create(app_ctx_t *ctx)
{
    lv_obj_t *content;
    lv_obj_t *scr = ui_std_screen("示例", &content);
    lv_obj_t *card;
    lv_obj_t *label;

    (void)ctx;

    card = ui_glass_card(content, 24, 8, 976, 96, CARD_RADIUS);

    label = lv_label_create(card);
    lv_obj_set_pos(label, 24, 20);
    lv_obj_set_style_text_font(label, FONT_TITLE, 0);
    lv_obj_set_style_text_color(label, theme_text(), 0);
    lv_label_set_text(label, "示例页面");

    return scr;
}

const app_desc_t app_foo_desc = {
    .id = "foo",
    .name = "示例",
    .icon150 = &img_app_foo_150,
    .kind = APP_PAGE,
    .create = app_foo_create,
};
```

页面函数签名固定为：

```c
lv_obj_t *(*create)(app_ctx_t *ctx);
```

不需要上下文时写 `(void)ctx;`。应用模块不得直接引用 `main.c` 的静态变量，
也不得 include 其他应用的内部头文件。

## 3. 注册到首页

在 `src/apps/registry.inc` 增加一行：

```c
APP_ENTRY(foo)
```

`app_registry.c` 会自动生成 descriptor 表。首页分页规则：

- 每页最多 6 个
- 3 列 × 2 行
- 第 1 页按顺序填 6 个
- 第 2 页继续填
- 当某页只有 1 或 2 个时自动居中

首页默认按 `registry.inc` 顺序排列；用户长按拖动后，顺序写入配置的
`app_order`。如果新增 App 还不在 `app_order` 中，会自动追加到末尾。
- 超过 12 个应用需要增加 tile 数量或调整分页逻辑

## 4. 生成图标

`gen_assets.py` 仍然在 `output/assets/`。在 `APPS` 和 `FOREGROUNDS` 中增加
`foo`，生成 `src/img_app_foo_150.c`。

然后：

1. `src/ui_images.h` 增加：

```c
LV_IMAGE_DECLARE(img_app_foo_150);
```

2. `handheld-ui.mk` 的 `HANDHELD_UI_IMAGES` 增加：

```make
img_app_foo_150.c \
```

3. `handheld-ui.mk` 的 `HANDHELD_UI_SOURCES` 增加：

```make
apps/foo/app_foo.c \
```

漏加会出现链接错误。

## 5. 页面布局约定

常用 helper：

| Helper | 用途 |
| --- | --- |
| `ui_std_screen()` | 应用页统一外壳 |
| `ui_std_screen_with_back()` | 带自定义返回回调的应用页外壳 |
| `ui_glass_card()` | 24px 圆角玻璃卡片 |
| `ui_section()` | 分组标题（16px） |
| `ui_row()` | 设置/关于标准行 |
| `ui_separator()` | 1px 分隔线 |
| `ui_icon_tile()` | 32px 彩色图标块 |
| `ui_chip()` | 胶囊标签 |
| `ui_empty_state()` | 纯文字空状态 |
| `ui_empty_state_image()` | 150px 图标空状态 |
| `ui_placeholder_screen()` | “功能开发中”占位页 |

布局建议：

- 内容卡片左右边距 24px
- 卡片圆角 `CARD_RADIUS`（24）
- 页面标题 24px
- 正文 18px，辅助文字 16px
- 设置行高 52/56px
- 图标块 32px
- 不要使用实时模糊

## 6. 定时器和资源释放

如果页面需要定时刷新：

```c
typedef struct {
    lv_obj_t *label;
    lv_timer_t *timer;
} foo_ctx_t;

static void foo_update(lv_timer_t *timer)
{
    foo_ctx_t *ctx = lv_timer_get_user_data(timer);
    /* 更新内容 */
}

static void foo_delete_cb(lv_event_t *e)
{
    foo_ctx_t *ctx = lv_event_get_user_data(e);

    lv_timer_delete(ctx->timer);
    free(ctx);
}

static lv_obj_t *app_foo_create(app_ctx_t *ctx)
{
    lv_obj_t *content;
    lv_obj_t *scr = ui_std_screen("示例", &content);
    foo_ctx_t *state = calloc(1, sizeof(*state));

    (void)ctx;

    if (!state)
        return scr;

    state->timer = lv_timer_create(foo_update, 1000, state);
    lv_obj_add_event_cb(scr, foo_delete_cb, LV_EVENT_DELETE, state);
    foo_update(state->timer);

    return scr;
}
```

必须保证：

- 定时器在 screen 删除时删除
- 页面 context 在 screen 删除时释放
- 不在回调中执行长时间阻塞操作

## 7. 导航与服务

- 首页图标和标签调用 `app_activate(app)`。
- `APP_PAGE` / `APP_SERVICE` 由 `app_activate()` 打开页面。
- `APP_TAKEOVER` 的图标先打开 `create()` 页面；页面条目带 `arg` 调用
  `app_activate(app, arg)` 时才写 session 请求并退出 UI，由 supervisor 启动
  外部引擎。视频应用已使用该模式。
- 应用页返回按钮由 `ui_std_screen()` 统一创建，调用 `ui_nav_back()`。
- 页面需要自己处理返回层级时，使用 `ui_std_screen_with_back()` 传入回调；
  文件页用它从子目录返回上一级，根目录才调用 `ui_nav_back()`。
- 从设置进入关于时，`ui_nav_open()` 会保存设置页，返回时回到设置。
- 不要新增界面内退出入口；停止 UI 使用串口 `S99ui stop`。
- 音乐等后台服务通过独立的 service client 通信，页面不直接持有 daemon 状态。

## 8. 构建和验证

```sh
python3 package/handheld-ui/tools/check-app-layout.py
output/host/bin/host-make handheld-ui-dirclean handheld-ui
output/host/bin/host-make
```

检查：

- 首页第 1/2 页分页和页码点
- 新图标在深/浅色下的对比度
- 点击图标和 24px 标签都能打开页面
- 返回按钮回到正确的上一页
- 页面定时器不会在返回后继续运行
- 串口 sysmon 的 render/FPS 没有明显恶化
- `rootfs.squashfs` 仍小于 7MiB

## 9. 常见错误

| 现象 | 原因 |
| --- | --- |
| 链接错误 `img_app_foo_150` | 没加 `handheld-ui.mk` 或没生成 C 文件 |
| 链接错误 `app_foo_desc` | `registry.inc` 没加 `APP_ENTRY(foo)` 或源文件没进 mk |
| 首页图标空白 | `ui_images.h` 没声明或 descriptor 图标不匹配 |
| 点击无反应 | 图标或标签没加 `LV_OBJ_FLAG_CLICKABLE` / 事件回调 |
| 返回后定时器还在跑 | 忘记 `LV_EVENT_DELETE` 清理 |
| 页面内容被裁切 | 没用 `content` 容器或超出 488 高度且未滚动 |
| 字体缺字 | `font_mi_*` 子集没有包含新中文字符 |

## 相关文件

- `src/app.h`
- `src/app_registry.c`
- `src/app_activate.c`
- `src/apps/registry.inc`
- `src/ui_common.h`
- `src/ui_nav.h`
- `handheld-ui.mk`
- `output/assets/gen_assets.py`
- `doc/11-app-architecture.md`
