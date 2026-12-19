# 变更记录 2026-12-19：播放器微优化（几何预计算、内核 control helper、进度行拆分）

- 日期：2026-12-19
- 主题：继续压低每帧固定开销、音频停止冗余 ioctl 和 OSD 进度行刷新量
- 关联包：`package/vdec-selftest`、内核 `v4l2-ctrls`
- 前置记录：[2026-12-18 播放器链路与会话复用性能优化](2026-12-18-player-perf-session.md)
- 后续修复：[2026-12-19 修复 seek 后首帧乱码（跨段 DPB 时间戳重复）](2026-12-19-fix-seek-timestamp.md)

## 修改内容

### 1. 预计算视频 plane 几何（`mp4play.c`）

- 将 `display_show()` 中每帧重复计算的比例、letterbox、`coded_fb` 缩放循环
  和源/目标坐标提取为 `display_compute_geometry()`，在 `display_open()` 时
  只计算一次并存入 `struct display` 的 `plane_x/y/w/h`。
- `display_show()` 每帧只做 `drmModeSetPlane()`，不再重复 64 位除法和分支。
- 几何日志仍在打开显示时打印一次，内容不变。

### 2. 内核 V4L2 extended-controls helper 栈扩容

新增板级内核补丁：

`board/allwinner/suniv-f1c100s/patch/linux/0027-v4l2-ctrls-expand-stack-helpers.patch`

- `v4l2_g_ext_ctrls_common()` 和 `try_set_ext_ctrls_common()` 的栈上
  `struct v4l2_ctrl_helper helper[4]` 扩大为 `helper[8]`。
- cedrus 每帧一次提交 5 个 request controls；原先 `count=5 > 4` 会触发
  `kvmalloc_array/kvfree`，现在全部走栈数组，消除每帧内核小内存分配。
- 重新 `linux-dirclean` 并完整构建内核；已确认重建后的
  `drivers/media/v4l2-core/v4l2-ctrls.c` 两处均为 `helper[8]`。

### 3. 音频 stop/drain 去冗余（`mp4play.c`）

- `struct audio_player` 增加 `pcm_active`：只有音频线程成功写过 PCM 后才置位；
  `audio_stop()` 仅在实际启动过 PCM 时调用 `pcm_stop()`，避免每段重复 DROP
  ioctl / 未准备 PCM 的失败调用。
- `audio_publish_locked()` 返回本次 `pcm_get_delay()` 得到的 delay；
  音频线程末尾 drain 循环复用该值，不再重复调用 `pcm_get_delay()`。

### 4. OSD 进度行拆分为三个小脏矩形（`video_osd.c`）

- 进度行绘制拆成 `draw_bottom_time_left()`、`draw_bottom_bar()`、
  `draw_bottom_time_right()` 三部分。
- 新增 `progress_geom_valid/progress_cur_w/progress_total_w` 记录上次渲染的
  时间文字宽度；宽度不变时 `OSD_DMG_PROGRESS_*` 分别刷新：
  - 当前时间区（通常 `74×30`）
  - 进度条+旋钮区（通常 `767×23`）
  - 总时长区（通常 `74×30`）
  合计约 88KB 拷贝/刷新，替代整行 `928×30` 的约 111KB。
- 当前/总时长跨小时导致文字宽度变化（如 `59:59` → `1:00:00`）时自动回退
  整行 `OSD_DMG_PROGRESS`，避免旧布局残留；全量重绘后重新记录几何。
- 进度条视觉像素与优化前保持一致。

### 5. 解码耗时诊断开关（可选）

- 新增 `MP4PLAY_SLOW_US` 环境变量（默认关闭）：设置阈值微秒后，
  `vdec_decode()` 打印 `vdec: slow breakdown ctrl/qbuf/reqq/wait` 分段耗时，
  便于实机判断是否需要双帧流水线解码。

## 验证

- 宿主 OSD 分区域重绘 == 整帧重绘逐像素对比通过，新增覆盖：
  - 时长变为 2 小时的小时格式
  - `59:59` 进度更新
  - `59:59` → `1:00:00` 时间宽度变化触发整行回退
  - 小时格式下 `1:00:01` 的拆分小矩形刷新
- 输入/双缓冲测试继续通过（含紧急按钮重绘、手势/胶囊清理）。
- 宿主预览暗色/亮色图像与上一版逐像素一致（ImageMagick AE=0）。
- `vdec-selftest`、内核和完整镜像构建通过。

构建产物：

- `mp4play`：157,332 B
- `handheld-ui`：8,783,780 B
- `rootfs.squashfs`：6,991,872 B（7 MiB 余量 348,160 B）
- `kernel.itb`：4,351,076 B（含 `v4l2-ctrls` helper[8] 补丁）
- rootfs 内 `mp4play`/`handheld-ui` 属主为 `root/root`
- `sysimage-nor.img` 分区魔数检查通过

## 待实机确认

1. 播放流畅度/OSD 交互保持上一版效果；进度条拖动与每秒刷新无差异。
2. 内核补丁生效后无 V4L2 控制提交错误（如 `unable to set frame controls`），
   播放/seek 行为正常。
3. 连续 seek 暂停/恢复时无多余 PCM DROP 报错，音画同步稳定。
4. 如需评估双帧流水线，可在实机运行：
   `MP4PLAY_SLOW_US=50000 mp4play -o /mnt/sd/test.mp4` 观察慢帧分段耗时。

## 回滚

1. 删除内核补丁 `0027-v4l2-ctrls-expand-stack-helpers.patch` 并重新构建内核。
2. 回退本记录涉及的 `mp4play.c`、`video_osd.c` 修改并重新构建完整镜像。
