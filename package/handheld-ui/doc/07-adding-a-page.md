# 07 新增页面/应用

本应用没有独立的 app 包或插件机制。新增一个页面就是在 `main.c` 中增加一个
`*_create()` 函数，并把它注册到首页 `apps[]`。

## 1. 写页面函数

推荐使用统一页面外壳：

```c
static lv_obj_t *foo_create(void)
{
    lv_obj_t *content;
    lv_obj_t *scr = ui_std_screen("示例", &content);
    lv_obj_t *card;
    lv_obj_t *label;

    card = ui_glass_card(content, 24, 8, 976, 96, CARD_RADIUS);

    label = lv_label_create(card);
    lv_obj_set_pos(label, 24, 20);
    lv_obj_set_style_text_font(label, FONT_TITLE, 0);
    lv_obj_set_style_text_color(label, theme_text(), 0);
    lv_label_set_text(label, "示例页面");

    label = lv_label_create(card);
    lv_obj_set_pos(label, 24, 56);
    lv_obj_set_style_text_font(label, FONT_ZH, 0);
    lv_obj_set_style_text_color(label, theme_text2(), 0);
    lv_label_set_text(label, "内容");

    return scr;
}
```

`ui_std_screen()` 已经包含：

- 应用页背景
- 状态栏
- 返回按钮
- 页面标题
- 可滚动内容容器
- 手势条

内容坐标从 `content` 的 `(0, 0)` 开始；屏幕坐标需要加上 `CONTENT_Y=112`。

## 2. 注册到首页

在 `apps[]` 中增加条目：

```c
static const app_t apps[] = {
    { "设置", &img_app_settings_150, settings_create },
    { "文件", &img_app_files_150, files_create },
    { "时钟", &img_app_clock_150, clock_create },
    { "计算器", &img_app_calc_150, calc_create },
    { "关于", &img_app_about_150, about_create },
    { "音乐", &img_app_music_150, music_create },
    { "照片", &img_app_photos_150, photos_create },
    { "视频", &img_app_video_150, video_create },
    { "示例", &img_app_foo_150, foo_create },
};
```

首页分页规则：

- 每页最多 6 个
- 3 列 × 2 行
- 第 1 页按顺序填 6 个
- 第 2 页继续填
- 当某页只有 2 个时自动居中
- 超过 12 个应用需要增加 tile 数量或调整分页逻辑

## 3. 生成图标

在 `gen_assets.py` 中：

1. 在 `APPS` 增加颜色和 codepoint（如果不需要字形可以保留占位 codepoint）：

```python
APPS = {
    ...
    'foo': (0xe8b8, (120, 120, 255), (60, 60, 200)),
}
```

2. 在 `FOREGROUNDS` 中增加绘制函数，或复用 `_glyph_fg()`：

```python
def fg_foo(S):
    fg = Image.new('RGBA', (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(fg)
    # 在这里画前景
    return fg

FOREGROUNDS = {
    ...
    'foo': fg_foo,
}
```

3. 运行生成脚本：

```sh
python3 output/assets/gen_assets.py
```

4. 检查生成的 `src/img_app_foo_150.c`。

## 4. 更新声明和构建列表

`src/ui_images.h`：

```c
LV_IMAGE_DECLARE(img_app_foo_150);
```

`handheld-ui.mk` 的 `HANDHELD_UI_IMAGES`：

```make
img_app_foo_150.c \
```

如果新增了字体或壁纸，也要加入 `HANDHELD_UI_FONTS` 或
`HANDHELD_UI_IMAGES`。漏加会出现链接错误。

## 5. 页面布局约定

常用 helper：

| Helper | 用途 |
| --- | --- |
| `ui_std_screen()` | 应用页统一外壳 |
| `ui_glass_card()` | 24px 圆角玻璃卡片 |
| `ui_section()` | 分组标题（16px） |
| `ui_row()` | 设置/关于标准行 |
| `ui_separator()` | 1px 分隔线 |
| `ui_icon_tile()` | 32px 彩色图标块 |
| `ui_chip()` | 胶囊标签 |
| `ui_empty_state()` | 纯文字空状态 |
| `ui_empty_state_image()` | 150px 图标空状态 |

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

static lv_obj_t *foo_create(void)
{
    lv_obj_t *content;
    lv_obj_t *scr = ui_std_screen("示例", &content);
    foo_ctx_t *ctx = calloc(1, sizeof(*ctx));

    if (!ctx)
        return scr;

    /* 创建控件 */

    ctx->timer = lv_timer_create(foo_update, 1000, ctx);
    lv_obj_add_event_cb(scr, foo_delete_cb, LV_EVENT_DELETE, ctx);
    foo_update(ctx->timer);

    return scr;
}
```

必须保证：

- 定时器在 screen 删除时删除
- `ctx` 在 screen 删除时释放
- 不在回调中执行长时间阻塞操作

## 7. 导航

- 首页图标和标签通过 `app_click_cb()` 调用 `app_open(app->create())`
- 应用页返回按钮由 `ui_std_screen()` 统一创建
- 从设置进入关于时，`nav_stack` 会保存设置页，返回时回到设置
- 不要新增界面内退出入口；停止 UI 使用串口 `S99ui stop`

## 8. 构建和验证

```sh
make handheld-ui-dirclean
make handheld-ui
make
```

检查：

- 首页第 1/2 页分页和页码点
- 新图标在深/浅色下的对比度
- 点击图标和 24px 标签都能打开页面
- 返回按钮回到正确的上一页
- 页面定时器不会在返回后继续运行
- 串口 sysmon 的 render/FPS 没有明显恶化

## 9. 常见错误

| 现象 | 原因 |
| --- | --- |
| 链接错误 `img_app_foo_150` | 没加 `handheld-ui.mk` 或没生成 C 文件 |
| 首页图标空白 | `ui_images.h` 没声明或 `apps[]` 名称不匹配 |
| 点击无反应 | 图标或标签没加 `LV_OBJ_FLAG_CLICKABLE` / 事件回调 |
| 返回后定时器还在跑 | 忘记 `LV_EVENT_DELETE` 清理 |
| 页面内容被裁切 | 没用 `content` 容器或超出 488 高度且未滚动 |
| 字体缺字 | `font_mi_*` 子集没有包含新中文字符 |

## 相关文件

- `src/main.c`
- `src/ui_images.h`
- `handheld-ui.mk`
- `output/assets/gen_assets.py`
- `doc/03-ui-flow.md`
- `doc/04-assets-and-fonts.md`
