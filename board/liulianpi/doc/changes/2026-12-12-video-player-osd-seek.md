# 变更记录 2026-12-12：视频应用、OSD 控制与 seek

- 日期：2026-12-12
- 主题：把 `mp4play` 接入首页“视频”应用，增加全屏 OSD、暂停、seek、
  ±10 秒和退出；音量跟随 UI 设置
- 关联包：`package/handheld-ui`、`package/vdec-selftest`

## 目标与范围

- 首页“视频”列出 `/mnt/sd` 顶层 `.mp4`
- 点击后 UI 退出，`session-run` 启动 `mp4play -o`
- OSD：播放/暂停、拖动进度条、±10 秒、退出、时间/进度
- 暂停保留最后一帧
- 音量跟随设置页；`mp4play` 不再覆盖用户音量
- v1 只支持 H.264 + AAC MP4；不做播放列表/字幕/音轨选择

## 实现

### 1. 视频应用与 session

- `src/apps/video/app_video.c`：扫描 SD 卡 `.mp4`，显示名称/大小；点击调用
  `app_activate(app_find("video"), path)`
- `src/app_activate.c`：`APP_TAKEOVER` 写 session 请求并请求 UI 退出
- `src/services/session_client.c`：原子写 `/var/run/handheld-session.req`
- `src/rootfs/usr/bin/session-run`：校验 `app=video`、`/mnt/sd/*.mp4`，解除
  fbcon、降低 `printk`，启动 `mp4play -o`
- `src/rootfs/usr/bin/ui-supervisor`：UI 退出后先处理 session，再重启 UI

### 2. OSD

新增 `src/video_osd.[ch]`：

- 使用 DRM overlay plane + ARGB8888 dumb buffer；视频保持 opaque primary
- 底部 1024×120 区域内的悬浮玻璃控制条：左右各留 32px、离底 14px，
  960×92、圆角 28、深色渐变、1px 半透明描边和柔和阴影
- 左侧 `-10s`、蓝色播放/暂停、`+10s` 三个圆形按钮；右侧音量减、
  音量加和关闭按钮；中间是时间（`01:23 / 03:45`）和 6px 进度条，
  当前进度用蓝色和白色圆点
- 图标来自 Material Symbols Rounded，时间使用 MiSans 20px 子集；
  资源由 `tools/gen-osd-assets.py` 生成 `src/osd_assets.[ch]`
- 触摸点击唤出，3 秒无操作自动隐藏；暂停时保持显示
- 拖动进度条预览并在松手时 seek；±10 秒直接 seek
- 触摸坐标按 evdev `EVIOCGABS` 范围缩放到 1024×600，再减去 OSD 的屏幕
  偏移；修复了之前用屏幕 Y 直接命中 OSD 局部按钮导致暂停无效的问题
- OSD 使用两块 ARGB8888 dumb buffer / framebuffer：只画后台 buffer，
  画完后用 `drmModeSetPlane()` 切换前台，避免写入正在扫描的 buffer
- 卡片背景（阴影/描边/渐变）缓存在一块普通内存中；拖动或时间变化时先
  `memcpy` 背景，再只重绘时间/进度/按钮，并限制约 30fps，给解码留 CPU
- 只在视觉状态变化时重绘；点 OSD 空白处不再触发整条重画
- 去掉了会整帧清空重画的 OSD 入场动画

### 3. 播放器

`mp4play.c`：

- 新增 `-o`：打开 OSD、读取 `/dev/input/event0`
- 用 `stss` 同步帧选择 seek 关键帧；从关键帧解码并丢弃目标 PTS 之前的帧
- seek 时重建 V4L2/DPB；音频按 AAC 1024 samples/帧定位并重置 faad2
- 暂停时关闭音频线程，但保留 video plane/vdec，最后一帧继续显示；
  恢复时按当前媒体位置重开音频
- 允许 `mp4play` 从目标时间开始；音频时钟增加 `base_us`
- 移除 `mp4play` 对 `Headphone Playback Volume` / `DAC Playback Volume` 的覆盖，
  音量由 UI 的 `audio_route_set_volume()` 管理

## 修复记录：首页视频图标误触发 takeover

首次实机点击首页“视频”图标时，UI 退出后 `session-run` 报
`bad video path`。根因不是文件名，而是 `APP_TAKEOVER` 的入口语义：

- 首页图标调用 `app_activate(video, NULL)`
- `app_activate()` 对所有 `APP_TAKEOVER` 无条件写 session 并退出 UI
- request 里 `path=` 为空，`session-run` 拒绝

修复：

- `app_activate()` 的 `APP_TAKEOVER` 分支在 `arg == NULL` 时先打开应用页面
  （视频列表）
- 只有列表条目带非空 path 调用时才写 session、退出 UI
- `session-run` 的错误日志带上实际 path：`bad video path: <...>`

修复后流程为：首页图标 → 视频列表 → 点击文件 → session → `mp4play -o`。

## 修复记录：OSD 外观、触摸命中与 LCD 日志

第二轮实机反馈：刚进入播放器时 LCD 会出现日志；OSD 能显示但样式像调试面板，
且点暂停没有反应。处理如下：

### LCD 日志

- 根因是 UI 退出时无条件调用 `platform_fbcon_bind(1)`，内核重新绑定 fbcon
  后把 `Console: switching to colour frame buffer device...` 和后续控制台
  输出画到 LCD。
- `session_client_pending()` 检查 session 请求；有请求时 UI 退出不再绑定
  fbcon，直接把显示留给播放器。
- `ui-supervisor`、`session-run` 启动时把 stdout/stderr 重定向到
  `/dev/ttyS0`（不存在时 `/dev/null`）；`session-run` 先降低 printk，再解绑
  vtconsole。UI、supervisor、播放器日志仍可在串口查看。
- `session-run` 的路径校验改为大小写不敏感的 `.mp4` 扩展名；视频列表只接受
  普通文件，避免目录名以 `.mp4` 结尾时被误点。

### OSD 外观

- 从“整条黑色调试条”改为悬浮玻璃卡片：不贴边、圆角、渐变、描边、阴影，
  按钮圆形化，播放/暂停用蓝色强调，进度条和旋钮重绘。
- 新增 `tools/gen-osd-assets.py`，从
  `output/assets/fonts/MaterialSymbolsRounded-UI.ttf` 和
  `MiSans-Medium.ttf` 生成 `osd_assets.c/.h`：
  `replay_10`、`forward_10`、`play`、`pause`、`close`、`volume_down`、
  `volume_up` 七个 48×48 图标，以及数字/冒号/斜杠/空格/减号的
  14×24 灰度字形。
- 图标按双线性 alpha 缩放到 24/30/36px，避免最近邻缩放产生锯齿。
- 控制条只在状态、秒数、拖动变化时重绘，避免每帧刷 OSD。

### 暂停无效

- 旧实现拿屏幕坐标 Y（约 480..600）直接和 OSD 局部坐标（24..96）比较，
  永远命中不到按钮。
- 新实现用 `last_y - (screen_h - OSD_H)` 得到 OSD 局部坐标，并按 evdev
  `EVIOCGABS(ABS_X/ABS_Y)` 的 min/max 把触摸原始值缩放到屏幕像素。
- 按下/释放都使用局部坐标命中；释放时优先用当前坐标，移出按钮时回退到
  按下时的按钮。
- 暂停仍保留最后一帧；OSD 在暂停期间不自动隐藏。

## 修复记录：OSD 点击闪烁

实机反馈点击 OSD 时整条控制条闪烁。根因是单 framebuffer 原地重绘：

- OSD 只有一块 `fb_id` / 一块 mmap，`osd_draw()` 直接把背景 `memcpy` 到
  这块正在被显示控制器扫描的内存，然后重画控件；
- 触摸按下时即使没命中按钮也会标脏，拖动时还会以接近 30fps 重复整块重绘；
- 120ms 入场动画每帧清空并完整重画 OSD，闪烁最明显；
- `drmModeDirtyFB()` 在 sun4i 上是空操作：`drm_gem_fb_create` 没有
  `.dirty` 回调，无法等 vblank 或做同步。

修复：

- 创建两块 dumb buffer / `fb_id`，`front` 指向当前显示 buffer；
- `osd_draw()` 只写 `back = 1 - front`，完成后再 `drmModeSetPlane()` 切换；
- 删除 `drmModeDirtyFB()`，删除入场动画；
- 静态卡片背景仍然缓存；
- 触摸只在实际视觉状态变化时标脏：按钮按下/移出/松开、暂停状态、
  时间秒数、进度拖动；点空白处不再重画；
- 保留约 30fps 的上限，避免拖动时抢占解码 CPU。

代价：多一块 1024×120×4 ≈ 480KiB 的 OSD framebuffer；加上背景缓存，
OSD 运行时约 1.4MiB 内存。

## 修复记录：拖动进度条后退回主界面

实机拖动进度条后，播放器没有 seek，而是直接重启 UI。串口日志：

```text
audio: AAC ...
video: 1024x608 display 1024x600 ...
device: /dev/video0 + /dev/media0
vdec: unable to query buffer: Invalid argument
video: playback error
ui-supervisor: session exited rc=0
```

根因是 seek 会关闭并重新打开 V4L2，但旧解码器的缓冲区没有完全释放：

- `mp4play.c` 的 `display_open()` 用 `drmPrimeFDToHandle()` 导入
  capture dma-buf，却从未关闭对应的 GEM handle；
- `display_close()` 只删除 DRM framebuffer，GEM handle 仍留在播放器
  长时间持有的 DRM fd 上；
- 每个 capture buffer 约 950KB，6 个约 5.7MB；seek 后旧 buffer 仍占用
  CMA，新的 `vdec_open()` 可能只能创建部分 buffer；
- `create_buffers()` 没检查 `VIDIOC_CREATE_BUFS` 返回的实际数量，随后
  `VIDIOC_QUERYBUF` 查询不存在的 index，返回 `EINVAL`；
- `mp4play` 把这次重建失败当成 `PLAY_ERROR` 退出，supervisor 重启 UI。

修复：

- `display_open()` 在 `drmModeAddFB2WithModifiers()` 成功后立即用
  `DRM_IOCTL_GEM_CLOSE` 关闭 GEM handle；AddFB2 失败时也关闭；
- `display_close()` 检查 `drmModeRmFB()` 返回值并打印失败；
- `create_buffers()` 检查实际创建的 buffer 数，少于请求数时明确报错；
- `query_and_map()` 的错误日志带上 buffer type 和 index，便于定位；
- 旧 framebuffer 释放后，V4L2 capture dma-buf 才能归还 CMA，下一次
  seek 重新打开解码器时才有足够连续内存。

## 修复记录：seek 后短暂黑屏

seek 时旧流程会先删除当前视频 framebuffer，再关闭解码器、重新打开
V4L2/DRM，并丢弃目标时间之前的所有帧。主 plane 在这段时间没有内容，
所以视频层会黑一下。

修复：

- `device_play()` 在 `PLAY_SEEK` 退出时把当前正在显示的 capture slot
  对应 FB 交给 `play_file` 暂存；
- `display_close_keep()` 只保留这一个 FB，删除其余 FB；旧解码器关闭后，
  该 FB 的 dma-buf 引用继续把这一帧留在屏幕上；
- 新解码器打开、新 FB 创建期间旧帧保持显示；
- 新目标帧第一次 `drmModeSetPlane()` 成功后，马上 `drmModeRmFB()` 释放
  seek-hold FB；
- 如果新段在显示首帧前再次 seek 或出错，保留的 FB 会继续传递或清理；
- 只保留当前一帧（约 950KB/1024×600），不保留全部 6 个 buffer，避免再次
  造成 CMA 不足。

串口会打印：

```text
display: hold fb 60 across seek
display: released seek-hold fb 60
```

## 新增：播放中音量控制

视频 OSD 右侧增加音量减/音量加两个圆形按钮：

- 每次调整 5%，范围 `0..100`
- 调整后音量按钮上方短暂显示当前百分比 1.5 秒
- `mp4play` 使用独立 mixer handle 实时设置
  `Headphone Playback Volume`（内部换算为 0..63），不覆盖 UI 设置
- 音量动作由 `osd_poll_action()` 消费，不会触发暂停或 seek
- 暂停、seek、恢复播放时都保持当前音量
- 进度条宽度从 560 缩到 460，为右侧三个按钮留空间
- 素材脚本新增 `volume_down` (0xE04D)、`volume_up` (0xE050)

持久化：

- 播放器每次调整后写 `/var/run/handheld-volume-pct`
- UI 下次启动时 `config_take_player_volume()` 读取该文件，更新
  `volume_pct=` 配置并保存，然后删除运行时文件
- 因此从视频退出后，主页/设置页显示的是播放中调整后的音量

## 修复记录：进入/退出视频时的控制台日志画面

现象：从视频列表进入播放器时，LCD 先黑屏并出现日志文本，然后才出视频；
播放结束返回 UI 时同样出现。

根因：

- UI 启动时虽然解绑了 fbcon，但 `/dev/fb0` 里仍保留着 boot/console 的旧
  文本；
- UI 释放 DRM 时，`drm_fbdev_generic` 恢复 fbdev，主 plane 把这份旧文本
  扫描到 LCD；
- 播放器退出后 `session-run` 立刻把 printk 恢复为 7，supervisor 又
  `sleep 1`，给了控制台文本更长的可见时间。

修复：

- `platform.c` 新增 `platform_fbdev_clear()`：按 `FBIOGET_FSCREENINFO`
  的 `smem_len` 把 `/dev/fb0` 写成全零；
- UI 启动时在解绑 fbcon 后清空 fb0；
- UI 带 session 请求退出时再次解绑 fbcon、清空 fb0，并先把 printk 降到 1；
- `session-run` 不再在播放器退出时恢复 printk；由 UI 在首页绘制完成后恢复；
- 删除 supervisor 在 session 结束后的一秒 `sleep`，立即重启 UI。

这样 handoff 期间 LCD 保持纯黑，控制台文本只留在串口和 `dmesg`。播放器
初始化本身的短暂黑屏仍然存在，但不会再出现日志画面。

## 构建

```sh
output/host/bin/host-make vdec-selftest-dirclean vdec-selftest
output/host/bin/host-make handheld-ui-dirclean handheld-ui
output/host/bin/host-make
```

结果：

- `mp4play` 目标二进制 132,728 B（stripped，含 OSD 图标/字形资源）
- `handheld-ui` 8,857,488 B
- `rootfs.squashfs` 7,000,064 B
- 7MiB 余量 339,968 B
- `sysimage-nor.img` 16MiB 生成成功

生成 OSD 资源：

```sh
python3 package/vdec-selftest/tools/gen-osd-assets.py
output/host/bin/host-make vdec-selftest-dirclean vdec-selftest
```

## 验证

主机验证：

```sh
python3 package/handheld-ui/tools/check-app-layout.py
python3 package/handheld-ui/tests/run-ui.py
python3 package/handheld-ui/tests/run-backend.py
sh -n package/handheld-ui/src/rootfs/usr/bin/session-run
sh -n package/handheld-ui/src/rootfs/usr/bin/ui-supervisor
```

已通过：app 布局检查、WiFi UI/配置测试、WiFi backend 测试、脚本语法。

### 实机待验收

- `modetest -M sun4i-drm` 确认 overlay plane 支持 ARGB8888、zpos 在视频之上
- 首页“视频”列表、点击播放、播放结束/退出后 UI 重启
- OSD 点击唤出/自动隐藏、播放/暂停、暂停保留最后一帧
- 反复点击 OSD、按住按钮、拖动进度条时控制条不整条闪烁/撕裂
- 拖动进度条 seek、±10 秒、seek 后音画同步
- seek 期间旧画面保持显示，不应出现视频层黑屏
- 连续 seek 至少 10 次不回到主界面，不出现 `unable to query buffer`
- 播放中按音量减/加，声音立即变化；暂停和 seek 后保持
- 退出视频后主页/设置页音量与播放中调整后的值一致
- 1024×600 和 720p 连续播放 30 分钟
- 音量跟随设置页；SD 卡拔出/插入
- 多次 seek 后 CMA/解码器恢复情况

## 已知限制与风险

- OSD 依赖 DRM overlay 平面和 ARGB8888；如果 sun4i-drm 的平面 alpha/zpos
  组合不支持，需要改用其他 OSD 方案
- 每次 seek 都会重建 V4L2/DPB；高频 seek 可能带来恢复延迟或 CMA 压力
- 暂停恢复按当前 PTS 重开音频，极端 B 帧/裁剪点可能有轻微音画偏移
- 只支持 H.264 + AAC MP4；1080p 不实时；无 HEVC/VP9/AV1
- OSD 双 framebuffer 加静态背景缓存约占 1.4MiB 内存；换取无撕裂和拖动速度
- OSD 只用图标和数字时间，不含中文按钮文字；图标/字形约 51KiB 源数据，
  压缩后对 squashfs 影响很小
- 当前 rootfs 仍受 7MiB 级别约束；后续音乐/投屏功能需要继续控制体积

## 回滚

1. 删除 `video_osd.[ch]`、`session-run`、`services/session_client.[ch]`、
   视频应用改动和 session/supervisor 改动
2. 恢复 `mp4play.c`、`handheld-ui.mk`、`vdec-selftest.mk`
3. 重新构建 `vdec-selftest`、`handheld-ui` 和完整镜像
