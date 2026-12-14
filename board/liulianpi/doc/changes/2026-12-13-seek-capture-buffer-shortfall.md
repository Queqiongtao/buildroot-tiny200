# 变更记录 2026-12-13：修复 seek 时 capture buffer 不足退出

- 日期：2026-12-13
- 主题：seek 保留旧帧导致新解码段少一个 capture buffer 时不再直接退出
- 关联包：`package/vdec-selftest`

## 现象

播放中 seek 后串口出现：

```text
display: hold fb 57 across seek
video: 1024x608 display 1024x600 max_ref=4 cap_bufs=9 samples=2694
vdec: created only 8/9 buffers for type 1
video: playback error
ui-supervisor: session exited rc=0
```

随后 UI 重启。

## 原因

seek 时为了不黑屏，播放器保留当前显示帧的 DRM framebuffer。该 FB 持有
一个 capture dma-buf 的引用，导致新解码段申请 9 个 capture buffer 时
CMA 只能再分配 8 个。

`vdec_open()` 原来把 `VIDIOC_CREATE_BUFS` 返回的“少于请求数量”当成
致命错误，所以 seek 恢复阶段直接失败。

## 实现

- `VIDIOC_CREATE_BUFS` 允许 CAPTURE 返回少于请求数量
- `vdec_open()` 保存实际创建数量到 `vdec.cap_count`
- 只映射和导出实际创建到的 capture buffer
- `mp4play` / `vdec_selftest` 使用实际数量初始化 DPB
- 实际数量少于 4 时仍然报错
- 串口打印实际使用数量：

```text
vdec: created only 8/9 buffers for type 1
vdec: capture buffers 8/9, continuing
vdec: using 8/9 capture buffers (seek hold)
```

OUTPUT buffer 仍然要求完整创建数量，避免 bitstream 队列不完整。

## 影响

- seek 保留旧帧时，新解码段可以使用 8 个 capture buffer 继续播放
- 旧帧在新段首帧显示后释放
- 实际 buffer 数量会作为 DPB 容量，索引不会越过实际分配
- 初始播放且 capture buffer 完整时行为不变

## 构建结果

- `mp4play` 132,728 B
- `handheld-ui` 8,779,684 B
- `rootfs.squashfs` 6,979,584 B
- 7MiB 余量 360,448 B

## 验证

- `output/host/bin/host-make vdec-selftest-dirclean vdec-selftest`
- 完整镜像构建通过
- 实机 seek：
  - 进度条拖动、±10 秒 seek
  - 串口出现 `using 8/9 capture buffers (seek hold)`
  - 不出现 `video: playback error`
  - 不退出播放器，不重启 UI
  - seek 后音画继续同步
- 连续多次 seek 不应累积 capture buffer 或 CMA 占用

## 回滚

1. 恢复 `create_buffers()` 在 CAPTURE 数量不足时返回错误
2. 恢复 `vdec_open()` 使用请求数量作为 `cap_count`
3. 恢复 `mp4play` / `vdec_selftest` 使用请求数量初始化 DPB
4. 重新构建 `vdec-selftest`
