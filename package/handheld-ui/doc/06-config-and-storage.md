# 06 配置与存储

## 持久化文件

`handheld-ui` 只使用两个持久化文件：

| 文件 | 内容 |
| --- | --- |
| `/root/.handheld-ui.conf` | 主题、音量 |
| `/root/.hwclock` | Unix 时间戳 |

没有数据库、缓存目录或用户配置目录。

## `/root/.handheld-ui.conf`

格式：

```text
theme=1
volume=40
```

字段：

| 字段 | 范围 | 说明 |
| --- | --- | --- |
| `theme` | `0` / `1` | `0` 浅色，`1` 深色 |
| `volume` | `0..63` | 耳机音量 |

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

- WiFi 状态
- 电池状态
- 背光亮度
- 文件搜索/分类过滤
- 音乐/照片/视频应用

这些项目在设置页或状态栏中显示固定文本/图标。

## 相关文件

- `src/main.c`：`config_load()`、`config_save()`、`time_load()`、`time_save()`、
  `files_create()`、`set_volume()`
- `doc/03-ui-flow.md`
- `doc/09-known-issues.md`
