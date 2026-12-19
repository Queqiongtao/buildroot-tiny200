# 变更记录 2026-12-19：修复 seek 后首帧乱码（跨段 DPB 时间戳重复）

- 日期：2026-12-19
- 主题：修复复用 V4L2 capture buffer 跨 seek 时 H264 参考帧时间戳撞号导致首帧乱码
- 关联包：`package/vdec-selftest`
- 前置记录：[2026-12-18 播放器链路与会话复用性能优化](2026-12-18-player-perf-session.md)

## 现象

首次拖动进度条（播放中 seek 或暂停 seek 预览）后，目标位置首帧视频画面乱码；
后续帧可能恢复或继续异常。

## 根因

持久化解码器复用 capture buffer 后，每个 seek 段都会重新调用
`h264_dpb_init()`，而该函数会把 `dpb->ts_counter` 清零：

- 新段第一帧 timestamp 从 `1000` 开始重新递增；
- 旧段 capture buffer 上仍保留 `copied_timestamp` 和旧段 timestamp；
- 旧段最近显示的 1~2 个 slot 还会被 `h264_dpb_reserve_slot()` 保留，
  但其余复用的 buffer 也可能留有旧 timestamp；
- cedrus 驱动在 `cedrus_write_frame_list()` / `_cedrus_write_ref_list()`
  中通过 `vb2_find_timestamp(cap_q, dpb->reference_ts, 0)` 按 timestamp
  反查 capture buffer；
- `vb2_find_timestamp()` 扫描队列全部 buffer，只看 `copied_timestamp` 与
  timestamp 是否相等，不区分所属 seek 段。新段时间戳与旧段残留值重复时，
  会找到旧 buffer 作为参考帧，导致 P 帧/目标预览帧解码错误。

首次拖动时播放刚开始不久，旧段 timestamp 范围较小，更容易与新段从
`1000` 重新开始的范围重叠，因此问题更明显。

## 修改

`package/vdec-selftest/src/vdec/h264_dpb.c/.h`

- 新增 `h264_dpb_set_ts_counter()` / `h264_dpb_get_ts_counter()`，允许调用方
  为 DPB 设置/读取跨段延续的时间戳计数器。

`package/vdec-selftest/src/mp4play.c`

- `struct video_session` 增加 `uint64_t ts_counter`。
- 每个 seek 段：
  - `h264_dpb_init()` 后用 `h264_dpb_set_ts_counter(&dpb, vs->ts_counter)`
    注入会话累计值；
  - `device_play()` 的 `out_display` 路径写回
    `vs->ts_counter = h264_dpb_get_ts_counter(&dpb)`（包括暂停预览/错误/
    seek/退出路径，计数不会回退）。
- 因每次 `begin_frame()` 都递增全局计数，同一 capture buffer 池上的旧
  timestamp 永不会被新段重复使用，`vb2_find_timestamp()` 只会命中当前段
  正确参考帧。

## 验证

- 宿主单元测试：连续两个 DPB 段共享计数器，各解码 20 帧，确认 timestamp
  严格递增且两段无交集（最后 timestamp 40000）。
- `h264_dpb` reserve 槽位测试继续通过。
- `vdec-selftest` 与完整镜像构建通过。

构建产物：

- `mp4play`：157,332 B
- `handheld-ui`：8,783,780 B
- `rootfs.squashfs`：6,991,872 B（7 MiB 余量 348,160 B）
- `kernel.itb`：4,351,076 B
- rootfs 内 `mp4play`/`handheld-ui` 属主为 `root/root`
- `sysimage-nor.img` 分区魔数检查通过

## 待实机确认

1. 开始播放 1 秒内首次拖动进度条（播放中 seek）首帧正常，无乱码。
2. 暂停状态首次拖动进度条预览首帧正常。
3. 连续 20 次以上快速 seek 无乱码、无 `decode error`。
4. 若仍有首帧异常，下一步在 seek 路径强制 STREAMOFF/STREAMON 重置 cedrus
   流状态（保留 V4L2 buffer/DRM FB/音频会话）。

## 回滚

回退本记录涉及的 `h264_dpb.c/.h` 与 `mp4play.c` 的跨段时间戳延续修改，并
重新构建 `vdec-selftest` 和完整镜像。
