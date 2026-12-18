# 变更记录 2026-12-15：OSD 文件名与播放结束行为

- 日期：2026-12-15
- 主题：OSD 显示当前视频文件名；自然播放结束停留最后一帧；关闭后返回视频列表
- 关联包：`package/vdec-selftest`、`package/handheld-ui`、`package/lvgl`
- 后续：文件名已移到顶部 OSD 栏、宽度增至 840，关闭叉叉改为顶部返回箭头；
  见 [2026-12-15-osd-topbar-side-hud](2026-12-15-osd-topbar-side-hud.md)

## 原因

现代 OSD 布局只显示时间、分辨率和进度，用户看不到当前播放的文件名。
另外 `mp4play` 自然播放结束后会直接退出释放 DRM，`ui-supervisor` 重启
`handheld-ui` 后回到首页，用户无法停留在最后一帧或继续选择其他视频。

## OSD 显示当前文件名

`mp4play` 不携带完整中文字库，因此文件名由 UI 预渲染：

- 点击视频列表条目时，`handheld-ui` 用 MiSans 24 + 中文 fallback 字体创建
  临时 label，宽度 500px，长文件名使用 `LV_LABEL_LONG_MODE_DOTS` 自动省略号
- 通过 `lv_snapshot_take(label, LV_COLOR_FORMAT_A8)` 渲染成 8 位 alpha 掩码
- LVGL 会给 label 增加 `line_height / 4`（此处 7px）的 ext draw 边距，写入前
  裁掉透明边距，固定输出 500×28 掩码
- 写入 `/var/run/handheld-video-title.bin`（临时文件 + `fsync` + rename）
- 二进制格式：魔数 `0x5444534f`、版本 `1`、宽度、高度（4 个小端
  `uint32_t`），随后是高度行、每行宽度字节的 alpha 数据
- `mp4play` 打开 OSD 时读取并删除该文件；大小、魔数和版本不合法时忽略
- OSD 有标题时顶部显示：

```text
▶ 当前文件名（最长 500px，超长省略号）   1024x600   01:23 / 03:45
```

- 没有标题文件（例如直接执行 `mp4play -o`）时保持原布局：

```text
▶ 01:23              1024x600               03:45
```

- `package/lvgl/lv_conf.h` 启用 `LV_USE_SNAPSHOT`；`mp4play` 不增加中文字体资源
- UI 每次启动都会清理可能残留的标题文件

## 播放结束停留最后一帧

`device_play()` 在 OSD 模式下自然结束时保留当前显示的 framebuffer：

- `out_display` 对 `PLAY_END && osd` 调用 `display_close_keep(held[0])`，
  释放解码 buffer 但保留最后一帧 FB
- `play_file()` 收到 `PLAY_END` 后不退出，进入 `ended` + `paused` 状态
- OSD 保持显示，位置设为总时长，进度条停在末尾，播放键显示播放图标
- 按播放键：`ended` 清除，从 0 秒重新播放
- 拖动进度条或按 `±10 秒`：退出 ended 状态，预览目标帧并继续保持暂停，
  再按播放从预览位置继续
- 按关闭按钮：正常退出 `mp4play` 并释放保留的 FB
- 未启用 OSD（`mp4play -l` 等命令行用法）时保持原有结束退出/循环行为

## 关闭后返回视频列表

- `mp4play` 因 OSD 关闭按钮退出时写 `/var/run/handheld-ui-open-video`
- `ui-supervisor` 重启 `handheld-ui` 后，`main()` 检查该标记
- 标记存在时删除标记，并通过 `app_open_root(app_find("video"))` 直接把
  视频列表作为根页面加载（无首页闪现）
- `ui_nav_show_root()` 清空导航栈并设置 `home_screen = NULL`；从视频列表
  按返回仍会正常创建并回到首页
- 标记不存在或视频页创建失败时仍按原逻辑显示首页
- 播放中关闭和播放结束后关闭都走同一返回视频列表流程

## 主要改动

- `package/handheld-ui/src/apps/video/app_video.c`
  - 点击条目时快照文件名并写入运行时标题文件
- `package/handheld-ui/src/app.h` / `app_activate.c`
  - 新增 `app_open_root()`
- `package/handheld-ui/src/ui_nav.h` / `ui_nav.c`
  - 新增 `ui_nav_show_root()`
- `package/handheld-ui/src/main.c`
  - 启动时消费返回视频列表标记、清理残留标题、直接打开视频列表
- `package/lvgl/lv_conf.h`
  - `LV_USE_SNAPSHOT 1`
- `package/vdec-selftest/src/video_osd.c`
  - 读取/绘制标题掩码，标题模式顶部布局与回退布局
- `package/vdec-selftest/src/mp4play.c`
  - 播放结束保留最后一帧、重播/结束 seek 状态、退出标记
- 文档：`README.md`、`board/liulianpi/doc/build/build-and-verify.md`、
  `package/handheld-ui/doc/02-boot-and-runtime.md`、
  `package/handheld-ui/doc/03-ui-flow.md`、
  `package/handheld-ui/doc/11-app-architecture.md`

## 构建结果

- `mp4play` 145,028 B
- `handheld-ui` 8,783,780 B
- `rootfs.squashfs` 6,983,680 B
- 7MiB 余量 356,352 B

## 验证

已完成：

- 宿主生成标题掩码：中文文件名、长文件名省略号、输出 500×28 A8 掩码、
  魔数/版本/尺寸正确
- 宿主 OSD 渲染：
  - 正常播放带中文文件名的顶部布局
  - 播放结束状态（进度条在末尾、播放图标、时间等于总时长）
  - 无标题回退布局
- 宿主输入回归：左右手势 30px 阈值、音量和亮度上滑/下滑通过
- 目标构建：`lvgl`、`handheld-ui`、`vdec-selftest` 构建通过
- 完整镜像构建通过
- rootfs 属主为 root/root
- `sysimage-nor.img` 分区魔数检查通过

待实机确认：

1. 中文文件名在 OSD 顶部正常显示，超长文件名显示省略号
2. 自然播放结束停留在最后一帧，不自动回首页
3. 结束后 OSD 保持显示，进度条在末尾，播放键显示播放图标
4. 结束后按播放从头重播
5. 结束后拖动进度条或 ±10 秒预览目标帧并保持暂停
6. 播放中关闭和结束后关闭都直接回到视频列表
7. 返回首页正常，其他应用的启动流程不受影响
8. 音量/亮度手势仍保持原有行为

## 回滚

1. 恢复 `LV_USE_SNAPSHOT 0` 并重新构建 `lvgl`
2. 删除 UI 文件名快照/标题文件逻辑
3. 删除 OSD 标题加载和标题布局
4. 删除 `PLAY_END` 保留最后一帧与 `ended` 重播状态
5. 删除返回视频列表标记和 `app_open_root()` / `ui_nav_show_root()`
6. 重新构建 `handheld-ui`、`vdec-selftest` 和完整镜像
