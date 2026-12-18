# 02 启动与运行

## 启动链

```mermaid
flowchart TD
    INIT["init"] --> S98["/etc/init.d/S98wifi"]
    S98 --> WPA["r8188eu + wpa_supplicant + udhcpc"]
    INIT --> S99["/etc/init.d/S99ui start"]
    S99 --> SUP["ui-supervisor"]
    SUP --> UI["/usr/bin/handheld-ui"]
    UI --> LOOP["lv_timer_handler() 主循环"]
    UI -->|"退出/崩溃"| SUP
    SUP -->|"存在 session 请求"| SESSION["session-run → mp4play -o"]
    SESSION -->|"播放器退出"| UI
    SUP -->|"普通退出，1 秒后重启"| UI
    SUP -->|"连续失败 5 次"| STOP["停止重启"]
```

`APP_TAKEOVER` 应用（当前是“视频”）不会在 UI 进程内全屏播放。UI 写
`/var/run/handheld-session.req` 后正常退出；supervisor 看到请求后先启动
`session-run`，播放器退出后再重启 UI。视频列表在启动播放前会把当前文件名
预渲染到 `/var/run/handheld-video-title.bin`；播放器用 OSD 关闭按钮退出时
写 `/var/run/handheld-ui-open-video`，UI 下次启动消费该标记并直接打开视频
列表，而不是首页。

同一份源码见 [diagrams/boot-flow.mmd](diagrams/boot-flow.mmd)。

## S99ui

文件：`src/rootfs/etc/init.d/S99ui`

```sh
DAEMON=/usr/bin/ui-supervisor
PIDFILE=/var/run/handheld-ui.pid
```

行为：

- `start`：如果 PID 文件存在且进程存活，直接返回；否则后台启动
  `ui-supervisor`，把 supervisor 的 PID 写入 `/var/run/handheld-ui.pid`
- `stop`：读取 PID，发送 `TERM`，删除 PID 文件
- `restart`：`stop` → `sleep 1` → `start`

注意：`stop` 杀的是 supervisor，不是直接杀 `handheld-ui`。supervisor 的
TERM trap 会负责结束子进程。

## S98wifi

文件：`board/allwinner/suniv-f1c100s/rootfs/etc/init.d/S98wifi`

`start` 后台启动 `/usr/bin/wifi-manager --daemon`，无网卡时也持续等待热插拔。
管理进程加载 `r8188eu`，网卡出现后启动 supplicant；`-D nl80211,wext`
兼容当前 WEXT 驱动。空配置也启动，供首次扫描使用。

关联成功后才启动 DHCP；网络切换、断开和关闭时清理旧客户端、IP、路由及 DNS。
`stop` 终止管理进程，由它结束 supplicant 和 DHCP。锁文件防止重复启动。
开关状态保存在 `/etc/wifi-disabled`，已有网络继续使用 `/etc/wpa_supplicant.conf`。

连接功能与故障定位见 [WiFi](10-wifi.md)。

## ui-supervisor

文件：`src/rootfs/usr/bin/ui-supervisor`

行为：

1. 循环启动 `/usr/bin/handheld-ui &`
2. `wait` 子进程
3. 如果 `/var/run/handheld-session.req` 存在，先运行 `session-run`
   - `session-run` 校验 app/path，降低 printk 并解绑 fbcon
   - 当前只接受 `app=video` 和 `/mnt/sd/*.mp4`（扩展名大小写不敏感）
   - 启动 `/usr/bin/mp4play -o <path>`，播放器退出后清理请求并立即重启 UI
   - UI 在 session 请求存在时不重新绑定 fbcon，并清空 `/dev/fb0`，避免旧
     console 文本在 DRM 释放时被恢复
   - `session-run` 不再在播放器退出时恢复 printk；UI 绘制完首页后恢复
4. supervisor、UI、`session-run`、`mp4play` 的日志都写串口 `/dev/ttyS0`，
   不再写 `/dev/console` 或 LCD；普通退出同时记 syslog
5. 非 session 失败计数加一，1 秒后重启
6. 连续失败达到 5 次时停止，避免无限崩溃循环
7. 收到 `TERM`/`INT` 时杀掉当前子进程并退出

因此：

- 界面内没有“退出”入口
- 调试时停止 UI 只能通过串口 `/etc/init.d/S99ui stop`
- `kill -9 $(pidof handheld-ui)` 会触发 supervisor 自动重启

日志示例：

```text
ui-supervisor: handheld-ui exited rc=0
ui-supervisor: too many failures, stopping
```

## handheld-ui 初始化

`main()` 位于 `main.c` 末尾，初始化顺序：

1. 注册 `SIGINT`/`SIGTERM`，调用 `platform_request_exit()`
2. `config_load()`
   - 读取 `/root/.handheld-ui.conf`
   - 字段：`theme=0/1`、`volume_pct=0..100`、`volume=0..63`、
     `app_order`、`click_sound=0/1` 和调试日志开关
   - 调用 `app_order_init(config_app_order())` 恢复首页图标顺序
3. `platform_time_load()`
   - 读取 `/root/.hwclock`，调用 `settimeofday()`
4. `platform_fbcon_bind(0)` + `platform_fbdev_clear()`
   - 解绑 framebuffer console，并把 `/dev/fb0` 清成黑色，避免 DRM 释放时
     恢复旧 console 文本
5. `platform_wait_for_path("/dev/dri/card0", 5000)`
6. `platform_wait_for_path("/dev/input/event0", 3000)`
7. `lv_init()`
8. `app_settings_init()`
   - 初始化设置页的 WiFi 字体
9. `lv_tick_set_cb(platform_tick_get)`
   - 使用 `gettimeofday()` 提供毫秒 tick
10. 初始化 DRM：
   - `lv_linux_drm_create()`
   - `lv_linux_drm_set_file("/dev/dri/card0", -1)`
   - 成功则 `backend = "drm"`
11. DRM 失败时：
    - 删除 display
    - 等待 `/dev/fb0`
    - `lv_linux_fbdev_create()`
    - `lv_linux_fbdev_set_skip_unblank(true)`
    - `lv_linux_fbdev_set_file("/dev/fb0")`
    - `backend = "fbdev"`
12. `lv_evdev_create(LV_INDEV_TYPE_POINTER, "/dev/input/event0")`
13. `ui_debug_log_apply()`
14. `audio_route_set_volume(config_volume())`
15. 创建 60 秒定时器 `time_save_cb`
16. 检查 `/var/run/handheld-ui-open-video`：
    - 存在则删除标记，并直接以视频列表作为根页面（无首页动画）
    - 同时清理可能残留的 `/var/run/handheld-video-title.bin`
    - 标记不存在或视频页创建失败时调用 `ui_nav_show_home()`
17. `platform_printk_set(7)`：fbcon 已解绑、fb0 已清黑，恢复内核日志级别
18. 打印后端信息：

```text
handheld-ui: 1024x600, drm, evdev /dev/input/event0
```

19. 主循环：

```c
while (!platform_exit_requested()) {
    lv_timer_handler();
    usleep(5000);
}
```

20. 退出时：
    - `click_sound_shutdown()`
    - `platform_time_save()`
    - 有 session 请求：printk 降到 1，解绑 fbcon，清空 `/dev/fb0`
    - 普通退出：`platform_fbcon_bind(1)`
    - return 0

## 主循环与定时器

LVGL 主循环每 5ms 调用一次 `lv_timer_handler()`。主要定时器：

| 定时器 | 周期 | 作用 |
| --- | --- | --- |
| `status_ctx_t.timer` | 1s | 状态栏时间、SD 挂载高亮 |
| `home_ctx_t.timer` | 1s | 首页时间、日期、SD、音量 |
| `clock_ctx_t.timer` | 1s | 时钟页 HH:MM:SS |
| `time_save_cb` | 60s | 写 `/root/.hwclock` |
| `theme_reload_timer` | 80ms | 主题切换后重载设置页 |
| LVGL sysmon | 1s | 调试日志开启时输出 FPS/CPU |

页面被删除时，对应的 `*_delete_cb()` 负责删除定时器并释放 `ctx`。

## 显示后端选择

| 条件 | 后端 |
| --- | --- |
| `/dev/dri/card0` 可用且 DRM set_file 成功 | DRM/KMS |
| DRM 创建或初始化失败 | fbdev `/dev/fb0` |
| 两者都失败 | 打印错误，恢复 fbcon，退出 |

DRM 是首选路径。fbdev 是兜底，功能和 UI 相同，但刷新路径不同。

## 输入

- 设备：`/dev/input/event0`
- 类型：`LV_INDEV_TYPE_POINTER`
- 打开失败时只打印错误，不退出；UI 仍会显示，但无法触摸
- GT911 的 I2C/中断/evdev 配置见
  [GT911 触摸接入](../../../board/liulianpi/doc/changes/2026-12-02-gt911-touch.md)

## 配置与时间

### `/root/.handheld-ui.conf`

```text
theme=1
volume_pct=60
volume=38
app_order=settings,files,clock,calculator,about,music,photos,video
```

- `theme=1` 深色
- `theme=0` 浅色
- `volume_pct` 范围 0..100
- `volume` 是兼容旧 UI 的 0..63 原始值
- `app_order` 是首页图标的逗号分隔 App ID 顺序

写入时机：

- 主题 switch 改变
- 音量滑杆改变
- 首页长按拖动图标排序
- 程序正常退出时保存时间，不重复保存配置

### `/root/.hwclock`

保存 Unix 时间戳：

```text
1700000000
```

启动时恢复到系统时间；运行中每 60 秒保存一次。

## 音量

`set_volume()` 接收 UI 的 `0..100` 百分比，转换成 Codec 的 6-bit
`0..63` 后调用 `tinymix`：

```sh
tinymix set 'Headphone Playback Volume' <0..63>
tinymix set 'Headphone PA Enable' 1
```

音量滑杆通过 `volume_cb()` 更新百分比、写配置并调用 `set_volume()`。

## 正常退出与异常退出

| 场景 | 行为 |
| --- | --- |
| `SIGINT`/`SIGTERM` | `quit=1`，主循环退出，保存时间，恢复 fbcon |
| `kill -9` | 无法捕获，进程直接结束；supervisor 重启 |
| 段错误/崩溃 | supervisor 记录 rc，1 秒后重启 |
| 连续失败 5 次 | supervisor 停止，避免死循环 |
| `/etc/init.d/S99ui stop` | 杀 supervisor，supervisor trap 杀 UI |

## 启动排查清单

```sh
ps | grep -E "handheld-ui|ui-supervisor"
ls -l /dev/dri/card0 /dev/input/event0 /dev/fb0
cat /var/run/handheld-ui.pid
dmesg | grep -iE "sun4i-drm|atomic|fb0|gt911"
cat /sys/kernel/debug/dri/0/clients
```

如果 UI 反复重启，先看串口是否打印：

```text
ui-supervisor: handheld-ui exited rc=...
```

以及 `handheld-ui` 自己的错误输出。

## 相关文件

- `src/main.c`
- `src/app_registry.c`
- `src/apps/registry.inc`
- `src/ui_nav.c`
- `src/rootfs/etc/init.d/S99ui`
- `src/rootfs/usr/bin/ui-supervisor`
- `handheld-ui.mk`
- `board/liulianpi/doc/build/build-and-verify.md`
