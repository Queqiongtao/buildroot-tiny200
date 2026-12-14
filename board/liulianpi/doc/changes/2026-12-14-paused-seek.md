# 变更记录 2026-12-14：暂停状态下 seek 保持暂停

- 日期：2026-12-14
- 主题：暂停时拖动进度条或 ±10 秒 seek 后保持暂停并显示目标帧
- 关联包：`package/vdec-selftest`

## 原因

暂停状态下的 seek 有两个问题：

- 顶层 `paused` 循环只更新了 OSD 时间，没有重新解码目标帧
- 在 `player_pause()` 中 seek 返回普通 `PLAY_SEEK`，顶层把它当成播放中的 seek，
  清除了暂停状态并继续播放

结果：暂停时拖动进度条后，要么画面不跟手，要么直接恢复播放。

## 实现

### 新增暂停 seek 结果

`player_pause()` 中 seek 返回 `PLAY_SEEK_PAUSED`，顶层不会清除暂停状态。

### 目标帧预览

暂停 seek 使用 `device_play(..., preview_only=true)`：

- 从目标位置前一个关键帧开始解码
- 继续使用 `display_frame()` 中 `pts < start_us` 的跳过逻辑
- 只显示目标位置的第一帧
- 显示后立即返回 `PLAY_PAUSE`
- 不初始化音频
- 使用 `seek_hold_fb` 保持当前画面，避免黑屏

### 顶层状态

- 暂停循环收到 seek 后设置 `paused_seek_us`
- 下一轮执行目标帧预览
- 预览完成后：
  - `paused = 1`
  - OSD 保持暂停图标
  - `start_us = 目标帧 PTS`
- 按播放后从目标位置继续，音频从目标位置重新打开

### 日志

暂停 seek 预览会打印：

```text
paused seek: 12 decoded, 1 displayed frames
display: hold fb 57 across seek
```

## 构建结果

- `mp4play` 132,728 B
- `handheld-ui` 8,779,684 B
- `rootfs.squashfs` 6,983,680 B
- 7MiB 余量 356,352 B

## 验证

- `output/host/bin/host-make vdec-selftest-dirclean vdec-selftest`
- 完整镜像构建通过
- 实机暂停状态：
  - 拖动进度条，画面跳到目标帧，OSD 保持暂停
  - `±10 秒` seek 后保持暂停
  - 不重新播放音频
  - 连续多次暂停 seek 正常
  - 按播放后从最后 seek 位置继续
  - 暂停 seek 期间不黑屏
  - 不出现 `video: playback error`，不退出播放器

## 回滚

1. 删除 `PLAY_SEEK_PAUSED`
2. `player_pause()` seek 恢复返回 `PLAY_SEEK`
3. 删除 `preview_only` 和暂停帧预览
4. 恢复顶层暂停循环只更新 OSD 时间
5. 重新构建 `vdec-selftest`
