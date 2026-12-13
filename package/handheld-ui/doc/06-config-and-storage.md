# 06 配置与存储

## 持久化文件

`handheld-ui` 自身使用两个持久化文件；WiFi 配置由独立管理进程持久化：

| 文件 | 内容 |
| --- | --- |
| `/root/.handheld-ui.conf` | 主题、音量、按键音效和调试开关 |
| `/var/run/handheld-volume-pct` | 播放器退出时回传的临时音量百分比 |
| `/root/.hwclock` | Unix 时间戳 |
| `/etc/wpa_supplicant.conf` | 多个已保存 WiFi 网络（0600） |
| `/etc/wifi-disabled` | 文件存在表示 WiFi 关闭 |

没有数据库或用户数据目录。

## `/root/.handheld-ui.conf`

格式：

```text
theme=1
volume_pct=60
volume=38
app_order=settings,files,clock,calculator,about,music,photos,video
click_sound=0
log_master=0
log_lvgl=1
```

字段：

| 字段 | 范围 | 说明 |
| --- | --- | --- |
| `theme` | `0` / `1` | `0` 浅色，`1` 深色 |
| `volume_pct` | `0..100` | 耳机音量百分比（新字段） |
| `volume` | `0..63` | 兼容旧 UI 的 Codec 原始值 |
| `app_order` | 逗号分隔的 App ID | 首页图标顺序；缺失项自动补齐 |
| `click_sound` | `0` / `1` | 按键音效，默认关闭；跟随系统音量 |
| `log_master` | `0` / `1` | 调试日志总开关，默认 `0` |
| `log_lvgl` | `0` / `1` | LVGL 调试日志分类，默认 `1` |

### 加载

`config_load()`：

- 使用 `fopen("/root/.handheld-ui.conf", "r")`
- 逐行解析
- 文件不存在时使用默认值：
  - `dark_theme = 1`
  - `volume_pct = 60`
  - `app_order` 使用注册表默认顺序
  - `click_sound = 0`（旧配置没有此项时也关闭）
- `app_order` 解析规则：
  - 未知 App ID 和重复 ID 忽略
  - 配置缺少的 App 按注册表顺序追加到末尾
  - 空值或旧配置没有该字段时使用默认顺序
- 优先读取 `volume_pct`
- 如果只有旧 `volume`，按 `(volume * 100 + 31) / 63` 迁移并立即保存
  - 例如旧值 `40` 迁移为 `63%`，实际音量不变
- `config_take_player_volume()` 随后检查
  `/var/run/handheld-volume-pct`：
  - 存在且为 `0..100` 时覆盖 `volume_pct`，调用 `config_save()` 并删除该文件
  - 该文件由 `mp4play` 在 OSD 音量调整后写入，使播放中调整的音量在
    返回 UI 后继续生效

### 保存

`config_save()` 重写整个文件：

```text
theme=1
volume_pct=60
volume=38
app_order=settings,files,clock,calculator,about,music,photos,video
click_sound=0
log_master=0
log_lvgl=1
```

`volume` 字段是按 `(volume_pct * 63 + 50) / 100` 计算的兼容值。

写入时机：

- 深色模式 switch 切换
- 音量滑杆变化
- 首页长按拖动图标排序
- 按键音效开关变化
- 调试日志总开关/分类开关变化

### 重置

```sh
rm -f /root/.handheld-ui.conf
/etc/init.d/S99ui restart
```

下次启动会使用默认深色主题和音量 40。

## `/root/.hwclock`

格式：

```text
1700000000
```

- 启动时 `platform_time_load()` 读取并 `settimeofday()`
- 运行中每 60 秒 `platform_time_save()`
- 正常退出时再保存一次

重置：

```sh
rm -f /root/.hwclock
```

如果系统没有 RTC，重启后时间会回到保存值或默认值。

## SD 卡

- 挂载点：`/mnt/sd`
- 文件页通过 `statvfs("/mnt/sd")` 判断是否挂载
- 可在 SD 卡内逐级进入目录；返回按钮在子目录中返回上一级，在根目录返回首页
- 路径栏显示 `SD 卡 / ...`，刷新按钮重新读取当前目录
- 使用 `lstat()` 读取，忽略符号链接、设备节点等特殊文件
- 每次最多读取 200 个条目
- 文件夹优先，然后按名称 `strcasecmp` 排序
- 文件显示大小（B/KB/MB）和类型：文件夹、视频、图片、音频、文档、文件
- 文件名/路径使用 `ui_font_mi_18` + CJK fallback，避免中文方框

### 文件页状态

| 状态 | 界面 |
| --- | --- |
| 未挂载 | “未检测到 SD 卡 / 插入 SD 卡后自动挂载” |
| 读取失败 | “SD 卡读取失败 / 请重新插拔 SD 卡” |
| 空目录 | “无文件 / 拷贝文件到 SD 卡后刷新” |
| 正常 | 路径栏 + SD 容量卡片（仅根目录）+ 文件列表 |

### 当前限制

- 没有搜索框和分类过滤；类型只通过行内图标和副标题区分
- 点击文件行没有打开/预览行为；只有文件夹可进入
- 文件列表不回退到父目录以外的系统路径
- 文件列表不支持滚动分页之外的虚拟化；最多 200 项

## WiFi

设置页支持扫描、触摸输入密码、多个网络保存和忘记网络。已保存网络在重启后自动重连。
`/etc/wpa_supplicant.conf` 仍是配置来源，启动时保留旧 network 块并补上
`update_config=1`。新密码先在内存中认证，成功后才替换旧凭据并 SAVE_CONFIG。
认证成功但 DHCP 失败仍保存有效凭据；保存失败另行显示。

配置和临时文件权限 0600；supplicant 以 umask 077 启动并通过临时文件/rename 保存。
关闭状态通过 `/etc/wifi-disabled` 持久化。刷 `rom` 保留 overlay，已有网络不会被空模板覆盖。

串口兼容命令：

```sh
wifi-connect "SSID" "password"
wifi-connect "SSID"       # 开放网络
wifi-status
wifi-ctl scan
wifi-ctl off
wifi-ctl on
wifi-ctl forget NETWORK_ID
```

自动化程序可把密码写入 `wifi-ctl connect SSID --password-stdin -` 的标准输入。
UI 不经过 shell，不把密码放入子进程参数或日志。旧版 `wifi-connect` 语法中，
密码仍会出现在调用者自己的参数中；其后不会再传给子进程 argv。
所有写操作由后台串行处理，不清空其他已存网络。

详细状态、期限、边界和测试见 [WiFi](10-wifi.md)。

## 调试日志

入口：

```text
设置 → 系统 → 调试日志
```

语义：

- `log_master=0`：所有调试分类静默
- `log_master=1` 且 `log_lvgl=1`：LVGL sysmon 和 user 级调试日志输出
- `log_master=1` 且 `log_lvgl=0`：只停 LVGL 调试日志
- 分类开关状态在总开关关闭时仍会保存
- `WARN` / `ERROR` 始终输出，避免完全看不到异常

实现：

- `debug_log_cats[]` 表驱动分类
- `lv_sysmon_performance_pause()` / `resume()` 控制 sysmon
- `lv_log_register_print_cb()` 过滤 `LV_LOG_LEVEL_USER`

不控制：

- 内核 `printk`
- USB/DRM/驱动日志
- WiFi 服务日志
- supervisor 退出日志

后续新增调试分类时，在 `debug_log_cats[]` 增加一项即可，页面会自动生成开关。

## 音量

用户界面的音量单位是 `0..100`，Codec 的
`Headphone Playback Volume` 是 6-bit 的 `0..63`。`audio_route_set_volume()`
负责转换后调用 `tinymix`：

```sh
# percent 0..100 -> hw = (percent * 63 + 50) / 100
tinymix set 'Headphone Playback Volume' <0..63>
tinymix set 'Headphone PA Enable' 1
```

`set_volume()` 在启动时调用一次，滑杆变化时再次调用。

如果 `tinymix` 不存在或控件名称变化，音量设置会失败但 UI 不会崩溃。

视频播放期间 UI 已退出，由 `mp4play` 的 OSD 音量按钮直接设置同一个
`Headphone Playback Volume` 控件，每次 ±5%。调整后把百分比写入
`/var/run/handheld-volume-pct`；UI 重启时
`config_take_player_volume()` 读取并保存到 `/root/.handheld-ui.conf`。
因此播放中调整的音量不会在退出视频后被旧配置覆盖。

按键音效通过后台线程启动系统已有的 `tinyplay`，播放内置短音，使用同一套音频路由和
系统音量，不修改 mixer 路由。连续触摸时最多保留一个待播放请求；设备忙或播放长时间
无响应时终止本次播放。开关关闭或音量为零时不播放，也会取消等待中的提示音。可运行
`python3 package/handheld-ui/tests/run-click-sound.py` 验证后台任务及失败处理；实际音量、
延迟和输出路由需要在板上验收。

## 占位功能

以下项目当前只是 UI 占位，没有真实硬件接入：

- 电池状态
- 背光亮度
- 文件打开/预览
- 音乐/照片应用

这些项目在设置页或状态栏中显示固定文本/图标。

## 相关文件

- `src/config.c`：`config_load()`、`config_save()` 和配置访问器
- `src/platform.c`：`platform_time_load()`、`platform_time_save()`
- `src/apps/files/app_files.c`：文件页
- `src/audio_route.c`：音量/PA
- `src/wifi_status.c`：WiFi 状态读取
- `board/allwinner/suniv-f1c100s/rootfs/etc/init.d/S98wifi`
- `board/allwinner/suniv-f1c100s/rootfs/usr/bin/wifi-connect`
- `board/allwinner/suniv-f1c100s/rootfs/usr/bin/wifi-status`
- `doc/03-ui-flow.md`
- `doc/09-known-issues.md`
