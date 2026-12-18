# 03 UI 流程

## 首页结构

```text
┌──────────────────────────────────────────────┐
│ 状态栏 0–40                                   │
│ 时间        SD / WiFi / USB / 电池            │
├──────────────────────────────────────────────┤
│ 3×2 应用区 0,104 1024×452                     │
│   [设置]   [文件]   [时钟]                    │
│   [计算器] [关于]   [音乐]                    │
│                                               │
│ 页码点 y=556                                  │
│ 手势条 y=590                                  │
└──────────────────────────────────────────────┘
```

- 状态栏下方不再显示时钟、日期、SD、USB 和音量块
- 应用区在状态栏和页码点之间垂直居中
- 首页不可垂直滚动
- 图标区是 `lv_tileview`，只允许水平滑动
- 第 1 页 6 个应用，第 2 页 2 个应用
- 第 2 页的两个图标居中排布
- 页码点跟随当前 tile 更新
- 长按图标约 400ms 进入拖动排序
- 拖动到左右边缘停留约 500ms 可切换页面
- 底部没有 Dock

## 首页创建顺序

`home_create()`：

1. 创建 screen，设置背景色
2. 加载 `wallpaper_home_dark/light`
3. `ui_statusbar()`
4. 创建 `lv_tileview`，位置 `(0, 104)`，高度 452
5. 创建 2 个 tile，调用 `home_page_fill(tile, 0/1)`
6. 每个应用创建一个 150×180 item 容器（阴影、图标、名称）
7. 注册 `LV_EVENT_VALUE_CHANGED`，更新页码点
8. 创建页码点容器

## 图标拖动排序

- 短按 item 打开应用
- 长按 400ms 后图标放大到约 1.06 倍、阴影增强并上浮
- 拖动时暂停 `tileview` 横向滚动
- 其他 item 实时让位，移动动画 150ms ease-out
- 拖动代理在透明顶层跟随手指，原 item 淡出
- 目标槽位直接留出完整 150×180 应用区域，不画边框或占位块
- 拖到屏幕左/右边缘并停留 500ms，页面平滑滑动切页
- 第一次跨页后锁定页面，本次拖动内不再切页或横向滚动
- 松手后拖动代理吸附到目标槽位并缩回 1.0，动画 160ms
- 排序完成后写入 `app_order`，不整页重建
- 页码点宽度过渡 120ms
- 拖动结束抑制一次点击，避免误启动应用或播放按键音
- 第 1 页固定 6 个、第 2 页固定 2 个；跨页移动只改变两页成员

## 应用分页

| 页面 | 应用 |
| --- | --- |
| 第 1 页 | 设置、文件、时钟、计算器、关于、音乐 |
| 第 2 页 | 照片、视频 |

`home_page_fill()` 规则：

- 每页最多 6 个
- 3 列 × 2 行
- 列 x：`129 / 437 / 745`
- 行 y：`0 / 200`（相对 tileview）
- 图标 150×150
- 图标下标签：MiSans DemiBold 24px，宽 150
- 当页只有 2 个应用时，x 改为 `283 / 591`，居中
- item 容器整体可点击

## 导航

```mermaid
stateDiagram-v2
    [*] --> Home
    Home --> Settings: 设置 / 设备组件
    Home --> Files: 文件
    Home --> Clock: 时钟
    Home --> Calc: 计算器
    Home --> About: 关于
    Home --> Music: 音乐
    Home --> Photos: 照片
    Home --> Video: 视频

    Settings --> About: 关于本机
    Settings --> Logs: 调试日志
    Logs --> Settings: 返回
    About --> Settings: 返回
    Settings --> Home: 返回
    Files --> Home: 返回
    Clock --> Home: 返回
    Calc --> Home: 返回
    Music --> Home: 返回
    Photos --> Home: 返回
    Video --> Home: 返回
```

同一份源码见 [diagrams/ui-navigation.mmd](diagrams/ui-navigation.mmd)。

### 打开应用

`ui_nav_open(scr)`：

- 当前 screen 是首页：`home_screen = NULL`，不压栈
- 当前 screen 不是首页：把当前 screen 压入 `nav_stack`
- `lv_screen_load_anim(..., LV_SCREEN_LOAD_ANIM_OVER_LEFT, 200, 0, from_home)`
- 从首页打开时，旧首页在动画结束后自动删除

### 返回

`ui_nav_back()`：

- `nav_depth > 0`：弹出最近一个 screen
- `nav_depth == 0`：重新 `home_create()`，设为 `home_screen`
- 使用 `LV_SCREEN_LOAD_ANIM_OVER_RIGHT, 200`

`nav_stack` 最大 4 层，避免无限嵌套。

## 页面清单

| 页面 | 创建函数 | 状态 | 说明 |
| --- | --- | --- | --- |
| 首页 | `home_create()` | 完成 | 状态栏、分页图标、长按拖动排序 |
| 设置 | `app_settings_create()` | 完成 | 设备卡片、网络、显示、声音、按键音效开关、系统 |
| 调试日志 | `app_logs_create()` | 完成 | 总开关 + LVGL 调试日志分类 |
| 文件 | `app_files_create()` | 完成 | SD 卡目录浏览、路径栏、类型标签 |
| 时钟 | `app_clock_create()` | 完成 | 大时间、日期、世界时钟/闹钟卡片 |
| 计算器 | `app_calculator_create()` | 完成 | 4×4 按键、错误显示 |
| 关于 | `app_about_create()` | 完成 | 设备/系统信息、滚动 |
| 音乐 | `app_music_create()` | 占位 | `ui_placeholder_screen()` |
| 照片 | `app_photos_create()` | 占位 | `ui_placeholder_screen()` |
| 视频 | `app_video_create()` | 完成 | SD 卡 MP4 列表；点击后预渲染文件名并 session 接管，关闭播放器后回到视频列表 |

## 应用页统一外壳

`ui_std_screen(title, &content)`：

- 设置背景图 `wallpaper_app_dark/light`
- 状态栏
- 40×40 返回按钮，位置 `(24, 50)`
- 24px 标题，位置 `(80, 56)`
- 内容容器：`(0, 112, 1024, 488)`
- 内容可垂直滚动
- 手势条 `(462, 590, 100, 4)`

因此所有应用页共享相同的头部、状态栏和返回行为。

## 调试日志页

入口：

```text
设置 → 系统 → 调试日志
```

页面：

- 总开关：`debug_log_master`
- 分类表：`debug_log_cats[]`
- 当前只有 `LVGL 调试日志`
  - caption：`FPS / CPU / render / flush`
- 分类开关状态保存在 `/root/.handheld-ui.conf` 的 `log_lvgl`
- 总开关状态保存在 `log_master`
- 总开关关闭时，分类开关仍可操作，但不产生日志
- `WARN`/`ERROR` 不受调试总开关影响

运行时：

- `debug_log_master && debug_log_lvgl` 为真时
  `lv_sysmon_performance_resume()`
- 否则 `lv_sysmon_performance_pause()`
- `lv_log_register_print_cb()` 过滤 `LV_LOG_LEVEL_USER`
- 后续新增分类只需往 `debug_log_cats[]` 加一项，页面自动生成开关

## 设置页主题切换

`theme_switch_cb()`：

1. `config_set_dark_theme()`
2. `config_save()`
3. 80ms 后 `theme_reload_cb()`
4. `theme_reload_cb()` 创建新的 `app_settings_create()`，使用
   `LV_SCREEN_LOAD_ANIM_NONE` 和 `auto_del=true` 替换当前设置页

因为首页壁纸/图标颜色依赖主题，返回首页时会重新 `home_create()` 并加载对应
深/浅资源。

## 定时器与生命周期

| 页面 | ctx/定时器 | 删除处理 |
| --- | --- | --- |
| 状态栏 | `status_ctx_t` + 1s timer | `status_delete_cb()` |
| 首页 | `home_ctx_t`，无周期定时器 | `home_delete_cb()` |
| 时钟 | `clock_ctx_t` + 1s timer | `clock_delete_cb()` |
| 设置 | 主题重载 80ms timer | `theme_timer_delete_cb()` |
| 设置 WiFi 行 | 3s timer | `settings_wifi_delete_cb()` |
| 时间保存 | 全局 60s timer | 进程退出时结束 |

所有页面都是 LVGL screen 对象。screen 删除时，注册在 screen 上的
`LV_EVENT_DELETE` 回调负责释放资源。

## WiFi

设置 → WiFi → 选择 SSID → 输入密码 → 连接。已保存的网络点击后立即尝试连接；
详情提供 IPv4、信号、修改密码、忘记网络。开放网络无需密码。
页面包含开关、刷新、取消连接；密码键盘支持大小写、数字符号、删除和显示密码。
返回页面不停止连接，显式取消才回滚本次尝试。失败后可重输密码。

状态栏和设置行读取后台快照；WiFi 页每 750ms 刷新，停留时约每 20s 请求扫描。
页面删除时清理 timer 和上下文，不向后台传递 LVGL 指针。
详见 [WiFi 状态机与测试](10-wifi.md)。

## 应用页滚动与布局

- 设置/关于页内容超过一屏，使用垂直滚动
- 文件页列表由 `count * 57` 高度的玻璃卡片承载；根目录额外显示 SD 容量卡片
- 计算器页面固定 4×4，不滚动
- 时钟页固定内容
- 占位页使用 150px 图标 + “功能开发中 / 敬请期待”

## 主题与视觉约定

- 深色为默认主题（`dark_theme = 1`）
- 状态栏时间 18px
- 页面标题/卡片标题/列表主名称/设置行标题 24px
- 分组标题/行值/路径/副标题 18px
- 说明文字/文件大小/页脚 16px
- 首页应用名 24px
- 大数字 48px
- 计算器按键 24px
- UI 图标 22/44px Material Symbols Rounded

## 相关文件

- `src/main.c`
- `src/apps/registry.inc`
- `src/app_registry.c`
- `src/ui_icons.h`
- `src/ui_images.h`
- `doc/04-assets-and-fonts.md`
- `doc/07-adding-a-page.md`
