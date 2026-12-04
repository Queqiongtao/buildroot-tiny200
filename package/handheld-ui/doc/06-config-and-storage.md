# 06 配置与存储

## 持久化文件

`handheld-ui` 自身使用两个持久化文件；WiFi 配置由系统脚本单独使用：

| 文件 | 内容 |
| --- | --- |
| `/root/.handheld-ui.conf` | 主题、音量 |
| `/root/.hwclock` | Unix 时间戳 |
| `/etc/wpa_supplicant.conf` | WiFi SSID/PSK |

没有数据库或用户数据目录。

## `/root/.handheld-ui.conf`

格式：

```text
theme=1
volume=40
log_master=0
log_lvgl=1
```

字段：

| 字段 | 范围 | 说明 |
| --- | --- | --- |
| `theme` | `0` / `1` | `0` 浅色，`1` 深色 |
| `volume` | `0..63` | 耳机音量 |
| `log_master` | `0` / `1` | 调试日志总开关，默认 `0` |
| `log_lvgl` | `0` / `1` | LVGL 调试日志分类，默认 `1` |

### 加载

`config_load()`：

- 使用 `fopen("/root/.handheld-ui.conf", "r")`
- 逐行 `sscanf`
- 文件不存在时使用默认值：
  - `dark_theme = 1`
  - `volume = 40`

### 保存

`config_save()` 重写整个文件：

```c
fprintf(f, "theme=%d\nvolume=%d\n", dark_theme, volume);
```

写入时机：

- 深色模式 switch 切换
- 音量滑杆变化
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

- 启动时 `time_load()` 读取并 `settimeofday()`
- 运行中每 60 秒 `time_save()`
- 正常退出时再保存一次

重置：

```sh
rm -f /root/.hwclock
```

如果系统没有 RTC，重启后时间会回到保存值或默认值。

## SD 卡

- 挂载点：`/mnt/sd`
- 文件页通过 `statvfs("/mnt/sd")` 判断是否挂载
- 通过 `opendir("/mnt/sd")` 读取目录
- 最多读取 200 个条目
- 文件夹优先，然后按名称 `strcasecmp` 排序
- 文件显示大小（B/KB/MB）

### 文件页状态

| 状态 | 界面 |
| --- | --- |
| 未挂载 | “未检测到 SD 卡 / 插入 SD 卡后自动挂载” |
| 读取失败 | “SD 卡读取失败 / 请重新插拔 SD 卡” |
| 空目录 | “SD 卡为空 / 拷贝文件到 SD 卡后刷新” |
| 正常 | SD 容量卡片 + 文件列表 |

### 当前限制

- 搜索框是视觉占位，未接输入法
- 分类胶囊“全部/图片/视频/文档/音频”是视觉占位，未过滤
- 点击文件行没有打开/预览行为
- 文件列表不支持滚动分页之外的虚拟化；最多 200 项

## WiFi

### 配置文件

`/etc/wpa_supplicant.conf`：

```text
ctrl_interface=/var/run/wpa_supplicant
ap_scan=1

network={
    ssid="MyAP"
    psk=...
}
```

仓库只提供空模板，真实密码不提交。根文件系统通过 JFFS2 overlay 挂载，
`/etc/wpa_supplicant.conf` 的修改会持久化到 overlay 分区。

### 串口配置

```sh
wifi-connect "SSID" "password"
```

开放网络：

```sh
wifi-connect "SSID"
```

`wifi-connect` 使用 `wpa_passphrase` 生成配置，`chmod 600`，然后重启
`/etc/init.d/S98wifi`。

### 状态

```sh
wifi-status
```

输出示例：

```text
state=up carrier=1 ssid=MyAP signal=-65 dBm ip=192.168.1.23
```

UI：

- 状态栏 WiFi 图标：`carrier=1` 时高亮
- 设置页 WiFi 行：`未检测到` / `未连接` / `SSID · -65 dBm` /
  `SSID · 等待 IP`
- 状态栏每秒读取 sysfs，设置页每 3 秒调用一次 `iw` + `getifaddrs()`

### 服务

```sh
/etc/init.d/S98wifi start
/etc/init.d/S98wifi stop
/etc/init.d/S98wifi restart
```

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

音量不是通过 ALSA mixer API 直接设置，而是调用 `tinymix`：

```sh
tinymix set 'Headphone Playback Volume' <0..63>
tinymix set 'Headphone PA Enable' 1
```

`set_volume()` 在启动时调用一次，滑杆变化时再次调用。

如果 `tinymix` 不存在或控件名称变化，音量设置会失败但 UI 不会崩溃。

## 占位功能

以下项目当前只是 UI 占位，没有真实硬件接入：

- 电池状态
- 背光亮度
- 文件搜索/分类过滤
- 音乐/照片/视频应用

这些项目在设置页或状态栏中显示固定文本/图标。

## 相关文件

- `src/main.c`：`config_load()`、`config_save()`、`time_load()`、`time_save()`、
  `files_create()`、`set_volume()`、WiFi 状态读取
- `board/allwinner/suniv-f1c100s/rootfs/etc/init.d/S98wifi`
- `board/allwinner/suniv-f1c100s/rootfs/usr/bin/wifi-connect`
- `board/allwinner/suniv-f1c100s/rootfs/usr/bin/wifi-status`
- `doc/03-ui-flow.md`
- `doc/09-known-issues.md`
