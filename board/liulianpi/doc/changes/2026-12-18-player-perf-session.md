# 变更记录 2026-12-18：播放器链路与会话复用性能优化

- 日期：2026-12-18
- 主题：降低播放期间每帧 CPU/系统调用开销，提升触摸/OSD 响应，并让多次拖动进度条/seek 复用解码与音频会话
- 关联包：`package/vdec-selftest`
- 前置记录：[2026-12-18 OSD CPU 重绘性能优化](2026-12-18-osd-cpu-redraw-opt.md)
- 后续：几何预计算、内核 control helper 扩容、音频清理和进度行拆分见
  [2026-12-19 播放器微优化](2026-12-19-player-micro-opt.md)

## 原因

上一轮只优化了 OSD 自身的绘制/混合路径；播放器主链路仍有几处明显开销：

1. **每帧 V4L2 控制提交过多**：`set_frame_controls()` 每帧连续发 5 次
   `VIDIOC_S_EXT_CTRLS`，且每帧调用 4 次 `clock_gettime` 做慢速诊断统计。
2. **解码等待期间不处理输入**：`vdec_decode()` 阻塞在 `select()` 等待
   media request，最长 300ms 不响应触摸/OSD。
3. **音频时钟读取过重**：`play_wait_until()` 每次 1~5ms 轮询都加锁并调用
   `pcm_get_delay()` ioctl；且 `base_us` 使用绝对起点，seek 后音频主时钟会因
   与相对 `mono` 时间不一致而回退为单调时钟。
4. **每次 seek 完整重建播放栈**：V4L2 open/S_FMT/CREATE_BUFS/EXPBUF、DRM
   AddFB2/RmFB、ALSA/faad2/MP4 audio 解析全部重做；保留旧帧还需要额外
   seek-hold FB，占用一个旧 capture buffer，使新解码段常降到 8/9 buffer。
   暂停状态按 `±10s` 或拖动进度条也会完整重开一次。
5. **暂停/等待轮询固定睡眠**：暂停循环固定 `usleep(20ms)`，触摸/按钮反馈有
   固定延迟；OSD 离散事件也被 30ms 拖动节流挡住。

## 修改内容

### 1. 每帧解码开销（`vdec_v4l2.c/.h`）

- `set_frame_controls()` 合并为 **一次** `VIDIOC_S_EXT_CTRLS` 提交 5 个
  control（decode/PPS/SPS/scaling/slice），每帧少 4 次 ioctl。
- `vdec_now_us()` 慢速诊断只在 `slow_threshold_us > 0` 时统计；默认关闭，
  正常播放每帧不再做 4 次时钟查询。
- `vdec_decode()` 等待 media request 改为 `select()` 10ms 分片（总超时仍
  300ms），每片回调可选 `poll_cb`，用于在解码等待期间 poll 输入/OSD；
  超时后尝试 `vdec_reset()` 清理/恢复请求状态。
- 新增 `vdec_reset()`：对所有 output request 执行
  `MEDIA_REQUEST_IOC_REINIT`，重置 `out_next`；若 request 仍处于 queued
  导致 reinit 失败，则执行 STREAMOFF/ON 恢复队列后再 reinit（不释放/重建
  已分配 buffer）。

### 2. 跨 seek 复用解码/显示会话（`mp4play.c`、`h264_dpb.c/.h`）

- 新增 `struct video_session`，在 `play_file()` 中只调用一次 `session_open()`：
  - V4L2 decoder、capture/output buffers、media requests 生命周期覆盖整个视频；
  - 所有 capture buffer 的 dmabuf 只导入一次 DRM，FB 全程复用；
  - 后续 seek/暂停预览/结束重播只调用 `vdec_reset()` + 重建 H264 DPB。
- 移除每段 `device_play()` 的 vdec/display open/close 和
  `display_close_keep()`/`hold_fb`/`seek_hold_fb` 逻辑。
- 新增 `h264_dpb_reserve_slot()`：新段开始时把上一段仍在主 plane 上显示的
  最近两个 capture 槽位（`screen_state.last/prev`）标记为保留，解码器不会
  覆盖它们；新段首帧真正 `SetPlane` 后再按原双帧缓冲节奏释放旧槽位。
  - seek 不再需要额外 hold FB，也不再导致新段少一个 capture buffer；
  - 连续 seek 不再重复分配/释放 CMA，消除逐次重建和碎片压力。
- 关键帧列表启动时构建并排序一次（`build_keyframe_index()`），每次 seek
  用二分查找替代扫描全部 sample。
- 串口保留帧日志改为 `display: hold slot N fb M`；进入播放器只打印一次
  `video:`/`device:`/`capture:` 初始化信息。

### 3. 音频会话复用与时钟优化（`mp4play.c`）

- `audio_open()` 只在进入播放器时执行一次：MP4 audio 解析、faad2 实例、
  PCM 设备、mixer 全程复用；新增 `audio_seek()` 在 seek/恢复时只重置 AAC
  解码器、起始 sample、时钟和线程状态，避免反复打开 ALSA/PCM 和重新解析
  MP4 audio track。
- `audio_stop()` 只停止线程并 `pcm_stop()` 丢弃队列；`player_pause()`/seek/
  段结束使用它，最终退出时才 `audio_close()` 释放全部资源。
- 音频线程在每次 `pcm_writei()` 后发布并缓存时间戳（`clock_us`、
  `written_clock_us`、`clock_mono_us`）；`audio_clock_us()` 在等待循环中
  做单调时间插值并封顶到已写位置，不再每次等待都加锁做
  `pcm_get_delay()` ioctl。
- 修正 seek 后音频时钟为“相对本段起点”的时间（`base_us` 含 AAC 帧边界
  偏移），seek 后音频主时钟仍能正常工作，而不是悄悄退回单调时钟。

### 4. 输入/OSD 响应（`video_osd.c/.h`、`mp4play.c`）

- 新增 `video_osd_wait(osd, timeout_ms)`：用 `poll()` 等待触摸输入，有事件
  立即唤醒；播放帧等待、暂停循环、音频拖尾等待都用它替代固定 `usleep`。
- `vdec_decode()` 等待期间通过 `control_poll_cb` 轮询触摸/OSD，按返回/暂停/
  seek 按钮不会等到当前帧解码完全结束才处理。
- `control_poll()` 先检查已挂起的 `pause_req/seek_req/exit_req`，避免解码
  等待回调里消费掉 OSD 事件后动作丢失。
- OSD 离散事件（`BTN_TOUCH` 按下/松开、按钮状态、手势首次触发显示胶囊、
  显示/隐藏切换）设置 `urgent`，绕过 30ms 拖动节流立即局部重绘；连续拖动
  进度条/音量亮度仍维持 30ms 节流。

## 未改变

- 全屏单层 ARGB OSD、悬浮卡片/胶囊视觉、30px 手势阈值、3s/1.5s 计时
- CMA 20 MiB
- 解码/显示语义与暂停 seek 保持暂停、播放结束停留最后一帧等交互

## 验证

宿主机测试：

- OSD 分区域重绘与整帧重绘逐像素对比全部场景通过。
- 输入/双缓冲测试通过（含离散按钮事件在 30ms 节流窗口内立即 `SetPlane`）。
- H264 DPB `reserve_slot` 测试通过：保留槽位不会被新帧分配，释放后可复用。

构建：

- `mp4play`：153,232 B
- `handheld-ui`：8,783,780 B
- `rootfs.squashfs`：6,991,872 B（7 MiB 余量 348,160 B）
- `kernel.itb`：4,350,692 B
- rootfs 内 `mp4play`/`handheld-ui` 属主为 `root/root`
- `sysimage-nor.img` 分区魔数检查通过

## 待实机确认

1. 1024×600 播放时 OSD 显示/隐藏、拖动进度条的帧率与操作延迟改善。
2. 播放中连续拖动进度条/按 `±10s` 20 次以上：响应稳定、无黑屏、无
   `video: playback error`，capture buffer/DRM FB 数量不递减。
3. 暂停状态连续 seek 预览：每次不再重开 V4L2/DRM，预览明显变快。
4. 焦点风险：cedrus 复用同一流上下文直接开始新 IDR 段时，若硬件/驱动需要
   STREAMOFF/ON 才能彻底复位，当前 `vdec_reset()` 仅在 reinit 失败时触发
   stream restart；如实机出现 seek 后首帧花屏/解码错误，需要把 stream
   restart 固定进 seek 路径或为该场景加回退。
5. seek 后音频主时钟与音画同步；多次暂停/恢复后无音频重复或错位。
6. 若 OSD 显示时仍持续掉帧，剩余瓶颈仍是全屏透明 ARGB 层扫描带宽，需要
   再评估分块小 plane 方案。

## 回滚

1. 回退本记录涉及的 `mp4play.c`、`vdec_v4l2.c/.h`、`h264_dpb.c/.h`、
   `video_osd.c/.h` 修改，恢复每段重开 V4L2/DRM/音频与 hold FB 逻辑。
2. 重新构建 `vdec-selftest` 和完整镜像。
