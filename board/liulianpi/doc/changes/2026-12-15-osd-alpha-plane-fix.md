# 变更记录 2026-12-15：修复顶部 OSD 不显示与底部 OSD 显示时手势失效

- 日期：2026-12-15
- 主题：顶部栏和侧边 HUD 改为不透明 XRGB8888，避开 sun4i 单 alpha plane 限制
- 关联包：`package/vdec-selftest`
- 前置记录：[顶部 OSD 栏、底部重排与左右竖向调节 HUD](2026-12-15-osd-topbar-side-hud.md)
- 后续：触摸交互改为手机播放器式，底部 OSD 透明度调低，顶部/HUD 背景调柔和；
  见 [2026-12-17-mobile-osd-interaction](2026-12-17-mobile-osd-interaction.md)

## 现象

- 播放时底部 OSD 正常出现，但顶部 OSD 栏始终不显示。
- 底部 OSD 显示时，在左右侧上下滑动无法调节或看不到音量/亮度反馈；
  底部 OSD 隐藏后侧边 HUD 才可能出现。

## 根因

F1C100s 使用 sun4i display backend，内核
`sun4i_backend_atomic_check()` 限制：

- F1C100s 对应的 sun4i quirk 没有 `supports_lowest_plane_alpha`
- `num_alpha_planes_max = 1`
- `fb->format->has_alpha` 为真或 plane alpha 非 opaque 都计为 alpha plane

此前三块 overlay plane 都使用 `ARGB8888`：

1. 底部 OSD 是 `ARGB8888`，占用唯一 alpha plane。
2. 顶部栏也是 `ARGB8888`，`drmModeSetPlane()` 返回 `-EINVAL`，顶部栏不显示。
3. 手势触发的侧边 HUD 也是 `ARGB8888`，同样提交失败。
4. `osd_top_update()` 提交失败后没有清除底部 OSD 的 dirty，每 30ms 反复
   重绘和提交失败的 top/HUD plane，持续串口打印错误并占用 F1C100s CPU，
   导致 OSD 显示时手势交互明显无响应。

## 修复

### Plane 格式分离

- 底部 OSD 保持 `DRM_FORMAT_ARGB8888`：保留半透明玻璃和圆角，是唯一
  alpha plane。
- 顶部栏改为 `DRM_FORMAT_XRGB8888`：无 alpha 位，不计入 alpha plane 数量。
- 侧边 HUD 改为 `DRM_FORMAT_XRGB8888`：同样不计入 alpha plane 数量。
- dumb buffer 创建函数增加格式参数，`drmModeAddFB2()` 使用对应格式。

### 不透明视觉调整

- 顶部栏改为 `1024×64` 贴顶不透明深色条（`x=0, y=0`），保留左侧
  `arrow_back` 返回按钮和右侧文件名（840×28）。
- 侧边 HUD 保持 `84×232`，音量贴左边缘 `x=0`，亮度贴右边缘
  `x=screen_w-84`；1024×600 时 `y=143..375`，位于顶部栏和底部 OSD 之间。
- 绘制前完整填充不透明渐变背景，再进行按钮/图标/文字/进度条混合，避免
  XRGB buffer 出现未初始化像素。

### 失败处理

- `osd_top_update()` 提交顶部栏失败时：尝试禁用顶部 plane，清空
  `top_plane_id`/`top_dirty` 并打印一次错误，不再每 30ms 重试。
- `osd_draw_hud()` 提交侧边 HUD 失败时：禁用 HUD plane，
  `hud_plane_id = 0`，恢复 `indicator_only` 单 plane 面板回退，不阻塞底部
  OSD 的 `dirty` 清除。
- 失败的错误日志：
  - `osd: top plane disabled after present failure`
  - `osd: hud plane disabled, using indicator fallback`

## 主要改动

- `package/vdec-selftest/src/video_osd.c`
- `board/liulianpi/doc/build/build-and-verify.md`

## 构建结果

- `mp4play` 149,124 B
- `handheld-ui` 8,783,780 B
- `rootfs.squashfs` 6,987,776 B
- 7MiB 余量 352,256 B

## 验证

已完成：

- 宿主渲染检查：
  - 全宽不透明顶部栏：返回箭头 + 中文长文件名
  - 底部 OSD 仍为 ARGB 半透明圆角布局
  - 左侧音量竖向 HUD `x=0, y=143..375`
  - 右侧亮度竖向 HUD `x=940, y=143..375`
  - 顶部栏 + 底部 OSD + 侧边 HUD 整屏组合互不重叠
- 宿主输入测试：
  - 顶部栏空白触摸不触发手势
  - 顶部返回按钮优先触发退出
  - 底部 OSD 可见时左侧音量手势正常更新并显示 HUD
  - 底部 OSD 可见时右侧亮度手势正常更新并显示 HUD
  - HUD 超时只隐藏 HUD，点击其他区域提前关闭
  - OSD 隐藏时仍只显示侧边 HUD
  - 单 plane 手势回退测试通过
- 目标构建：`vdec-selftest` 构建通过
- 完整镜像构建通过
- rootfs 属主与 `sysimage-nor.img` 分区魔数检查通过

待实机确认：

1. 串口出现 `osd: top plane ... 1024x64 at 0,0 ...` 和 `osd: hud plane ...`
2. 底部 OSD 显示时顶部栏同时显示，没有 `SetPlane(top/hud)` 的 `-EINVAL`
3. 底部 OSD 显示时左右上下滑动可调音量/亮度并显示对应竖向 HUD
4. 底部 OSD 隐藏后侧边 HUD 仍可正常显示
5. 四块 plane（视频 + 底部 OSD + 顶部栏 + 侧边 HUD）同屏无闪烁、无 CMA 失败
6. 若人为让顶部/HUD plane 失败，只打印一次错误并回退，不再卡顿

## 回滚

1. 恢复顶部栏和侧边 HUD 使用 `DRM_FORMAT_ARGB8888`
2. 恢复 `osd_top_update()` / `osd_draw_hud()` 重试逻辑
3. 重新构建 `vdec-selftest` 和完整镜像
4. 注意回滚会重新触发 F1C100s 单 alpha plane 限制，仅适合与其他渲染方案一起回退
