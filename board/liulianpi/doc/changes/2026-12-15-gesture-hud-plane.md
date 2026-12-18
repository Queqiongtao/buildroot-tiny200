# 变更记录 2026-12-15：音量/亮度调节改为独立 HUD overlay

- 日期：2026-12-15
- 主题：音量和亮度调节 HUD 移到独立 overlay plane，不再和底部 OSD 重合
- 关联包：`package/vdec-selftest`
- 后续：HUD 已改为左右竖向胶囊，顶部新增文件名/返回栏，底部重排；
  见 [2026-12-15-osd-topbar-side-hud](2026-12-15-osd-topbar-side-hud.md)

## 原因

原音量/亮度调节面板与底部 OSD 共用同一块 160px ARGB overlay，面板位于
屏幕左右边缘并占用 OSD 区域；调节时会替换底部 OSD 画面，视觉上相互重合。

## 实现

- 使用第二块小型 DRM overlay plane 专门绘制调节 HUD：
  - F1C100s 后端有 4 个 plane（1 primary + 3 overlay）
  - 当前视频 plane 与 OSD plane 之外，再选一个 ARGB8888 overlay plane
  - HUD 双层 dumb buffer 尺寸 `400×64`，占用约 200KB CMA
  - 不扩大现有 160px OSD overlay，避免额外 660KB CMA 压力
- HUD 位置固定在底部 OSD 上方居中：
  - `x = (screen_w - 400) / 2`，`y = screen_h - OSD_H + CARD_Y - 26 - 64`
  - 1024×600 时为 `x=312, y=364`
  - 底部 OSD 卡片顶部为 `y=454`，HUD 与卡片间隔 26px
- HUD 为横向胶囊：
  - 音量：音量图标 + 横向进度条 + `60%`
  - 亮度：亮度图标 + 横向进度条 + `70%`
  - 继续使用现有图标和数字/`%` 字形，不新增字体资源
- 手势逻辑：
  - 左侧音量、右侧亮度、30px 触发阈值保持不变
  - 触发后显示 HUD；滑动时实时更新
  - OSD 显示时保持 OSD 原样，不再切换 `indicator_only` 或隐藏 OSD
  - OSD 隐藏时只显示 HUD
  - 松手后 HUD 保留 1.5 秒再隐藏
  - HUD 显示期间点击非边缘区域可提前关闭 HUD
- 失败回退：
  - 第二块 overlay plane 不存在或 buffer 创建失败时，继续使用原来的单
    plane 左右面板逻辑，不影响播放器启动
- 串口日志新增：

```text
osd: hud plane <id> 400x64 fb <a>/<b>
```

回退时打印：

```text
osd: no second overlay plane, indicator fallback enabled
```

## 主要改动

- `package/vdec-selftest/src/video_osd.c`
  - 抽取通用 dumb buffer 创建/销毁辅助
  - 新增 HUD plane 查找、buffer、绘制、显示/隐藏和超时逻辑
  - 手势触发和新触摸处理仅在有第二块 plane 时走独立 HUD，否则保持旧路径
- `board/liulianpi/doc/build/build-and-verify.md`
- `README.md`

## 构建结果

- `mp4play` 149,124 B
- `handheld-ui` 8,783,780 B
- `rootfs.squashfs` 6,987,776 B
- 7MiB 余量 352,256 B

## 验证

已完成：

- 宿主渲染检查：
  - 音量 HUD（图标 + 进度条 + 60%）
  - 亮度 HUD（图标 + 进度条 + 70%）
  - HUD 与底部 OSD 同屏：HUD 矩形 `x=312, y=364, w=400, h=64`，
    OSD 卡片顶部 `y=454`，间隔 26px，不重叠
- 宿主输入测试：
  - 20px 死区不显示 HUD、不改变音量
  - 音量上滑显示 HUD，底部 OSD 保持可见且未被禁用
  - 亮度下滑显示 HUD，位置和 plane 正确
  - 1.5 秒后只隐藏 HUD plane，不隐藏 OSD
  - 点击非边缘区域关闭 HUD，不关闭 OSD
  - OSD 隐藏时调节只显示 HUD
  - 无第二块 plane 时原单 plane 手势回归测试通过
- 目标构建：`vdec-selftest` 构建通过
- 完整镜像构建通过
- rootfs 属主为 root/root
- `sysimage-nor.img` 分区魔数检查通过

待实机确认：

1. 串口出现 `osd: hud plane ...`，未回退到单 plane 模式
2. 调节音量和亮度时 HUD 显示在底部 OSD 上方，二者不重叠
3. 调节时底部 OSD 保持显示且状态胶囊同步更新
4. OSD 隐藏时只出现调节 HUD
5. 第二块 overlay plane 与视频、OSD 同时显示无异常、无闪烁
6. 连续 seek/结束状态后 HUD 仍能正常显示和隐藏

## 回滚

1. 恢复 `video_osd.c` 中单 plane 的 `draw_indicator_panel` 路径
2. 删除第二块 HUD plane 的查找、buffer、绘制和显示逻辑
3. 恢复手势触发时设置 `indicator_only` 的旧行为
4. 重新构建 `vdec-selftest` 和完整镜像
