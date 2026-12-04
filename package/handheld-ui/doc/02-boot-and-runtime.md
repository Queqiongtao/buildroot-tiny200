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
    SUP -->|"1 秒后重启"| UI
    SUP -->|"连续失败 5 次"| STOP["停止重启"]
```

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

行为：

1. `modprobe r8188eu`
2. 等待 `/sys/class/net/wlan0` 最多 10 秒
3. `ifconfig wlan0 up`
4. 如果 `/etc/wpa_supplicant.conf` 没有 `network={}`，只加载驱动并退出
5. 有配置时启动 `/usr/sbin/wpa_supplicant -B -i wlan0 -D nl80211`
6. `udhcpc -i wlan0 -b` 获取 DHCP 地址
7. `stop` 时终止 `wpa_supplicant`/`udhcpc` 并 down 接口

用户配置：

```sh
wifi-connect "SSID" "password"
wifi-status
```

`S98wifi` 在 `S99ui` 之前运行，因此 UI 启动后状态栏/设置页可以读到
`wlan0` 状态。

## ui-supervisor

文件：`src/rootfs/usr/bin/ui-supervisor`

行为：

1. 循环启动 `/usr/bin/handheld-ui &`
2. `wait` 子进程
3. 任何退出（正常或崩溃）都向 `/dev/console` 和 syslog 打印
4. 失败计数加一
5. 1 秒后重启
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

1. 注册 `SIGINT`/`SIGTERM`，设置 `quit`
2. `config_load()`
   - 读取 `/root/.handheld-ui.conf`
   - 字段：`theme=0/1`、`volume=0..63`
3. `time_load()`
   - 读取 `/root/.hwclock`，调用 `settimeofday()`
4. `fbcon_set_bind(0)`
   - 解绑 framebuffer console，避免 console 输出覆盖 UI
5. `wait_for_path("/dev/dri/card0", 5000)`
6. `wait_for_path("/dev/input/event0", 3000)`
7. `lv_init()`
8. `lv_tick_set_cb(tick_get_cb)`
   - 使用 `gettimeofday()` 提供毫秒 tick
9. 初始化 DRM：
   - `lv_linux_drm_create()`
   - `lv_linux_drm_set_file("/dev/dri/card0", -1)`
   - 成功则 `backend = "drm"`
10. DRM 失败时：
    - 删除 display
    - 等待 `/dev/fb0`
    - `lv_linux_fbdev_create()`
    - `lv_linux_fbdev_set_skip_unblank(true)`
    - `lv_linux_fbdev_set_file("/dev/fb0")`
    - `backend = "fbdev"`
11. `lv_evdev_create(LV_INDEV_TYPE_POINTER, "/dev/input/event0")`
12. `set_volume(volume)`
13. 创建 60 秒定时器 `time_save_cb`
14. `home_screen = home_create()`
15. `lv_screen_load(home_screen)`
16. 打印后端信息：

```text
handheld-ui: 1024x600, drm, evdev /dev/input/event0
```

17. 主循环：

```c
while (!quit) {
    lv_timer_handler();
    usleep(5000);
}
```

18. 退出时：
    - `time_save()`
    - `fbcon_set_bind(1)`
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
volume=40
```

- `theme=1` 深色
- `theme=0` 浅色
- `volume` 范围 0..63

写入时机：

- 主题 switch 改变
- 音量滑杆改变
- 程序正常退出时保存时间，不重复保存配置

### `/root/.hwclock`

保存 Unix 时间戳：

```text
1700000000
```

启动时恢复到系统时间；运行中每 60 秒保存一次。

## 音量

`set_volume()` 调用 `tinymix`：

```sh
tinymix set 'Headphone Playback Volume' <0..63>
tinymix set 'Headphone PA Enable' 1
```

音量滑杆通过 `volume_cb()` 更新 `volume`、写配置并调用 `set_volume()`。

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
- `src/rootfs/etc/init.d/S99ui`
- `src/rootfs/usr/bin/ui-supervisor`
- `handheld-ui.mk`
- `board/liulianpi/doc/build/build-and-verify.md`
