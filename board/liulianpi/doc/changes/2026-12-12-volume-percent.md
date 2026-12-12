# 变更记录 2026-12-12：音量改为 0..100 百分比

- 日期：2026-12-12
- 主题：界面音量统一为 0..100，Codec 仍使用 0..63
- 关联包：`package/handheld-ui`、`package/vdec-selftest`

## 原因

F1C100s Codec 的 `Headphone Playback Volume` 是 6-bit 控件：

```text
0..63
```

TLV 为 -63 dB 到 0 dB、每级 1 dB：

- `0`：静音
- `63`：0 dB，硬件最大音量

旧 UI 直接显示原始寄存器值，所以最大看起来只有 63。63 实际就是 100%。

## 实现

### 配置

- `volume_pct=0..100`：新的用户音量百分比
- `volume=0..63`：保留给旧 UI 的兼容值
- 新配置优先读取 `volume_pct`
- 只有旧 `volume` 时按 `(volume * 100 + 31) / 63` 迁移并保存
- 默认音量改为 60%

`config_save()` 同时写：

```text
volume_pct=60
volume=38
```

### UI

- 设置页滑杆范围 0..100，标签显示百分比
- 首页音量值显示百分比
- `audio_route_set_volume()` 接收百分比，内部转换：

```c
hw = (percent * 63 + 50) / 100;
```

### 视频 OSD

- 音量按钮每次 ±5%
- OSD 数值显示 0..100
- 播放器读取当前 Codec 值并换算为百分比
- 调整后写 `/var/run/handheld-volume-pct`
- UI 启动时读取并保存到 `volume_pct`
- 旧 `/var/run/handheld-volume` 不再读取

## 迁移效果

旧配置 `volume=40` 会迁移为 `63%`，实际 Codec 值仍是 40，音量不变。
新安装默认 60%。

## 构建结果

- `handheld-ui` 8,775,580 B
- `mp4play` 132,728 B
- `rootfs.squashfs` 6,963,200 B
- 7MiB 余量 376,832 B

## 验证

- `python3 package/handheld-ui/tests/run-ui.py`
  - 覆盖旧值迁移、百分比配置、0..63 映射、运行时音量回传
- 构建 `handheld-ui` 和 `vdec-selftest`
- 实机确认：
  - 设置页 0..100
  - 首页显示百分比
  - 视频 OSD 每次 ±5%
  - 100% 对应 Codec 63
  - 旧配置迁移后实际音量不变

## 回滚

1. 恢复 `config.c` 的 0..63 范围和旧运行时路径
2. 恢复 `audio_route.c` 直接写 Codec 值
3. 恢复设置页/首页/OSD 的 0..63 显示
4. 重新构建
