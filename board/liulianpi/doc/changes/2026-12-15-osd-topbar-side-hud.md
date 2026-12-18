# 变更记录 2026-12-15：顶部 OSD 栏、底部重排与左右竖向调节 HUD

- 日期：2026-12-15
- 主题：文件名/返回按钮移到顶部 OSD 栏；底部重排；音量和亮度改为左右竖向 HUD
- 关联包：`package/vdec-selftest`、`package/handheld-ui`
- 后续修复：顶部栏和侧边 HUD 改用不透明 `XRGB8888`，避开 sun4i 单 alpha
  plane 限制；坐标变为顶部贴顶 `1024×64`、HUD 贴左右边缘，见
  [2026-12-15-osd-alpha-plane-fix](2026-12-15-osd-alpha-plane-fix.md)

## 原因

原底部 OSD 同时承载文件名和关闭叉叉，底部控制行右侧被退出按钮占据；
音量和亮度调节又改成了底部上方居中的横向胶囊，用户希望音量/亮度分别在
左右两侧竖向显示，并把退出放到顶部左侧、用返回标志替代叉叉。

## 顶部 OSD 栏

新增第三块 ARGB8888 overlay plane，在屏幕顶部绘制 `960×60` 玻璃条：

- 位置：屏幕 `x=32, y=14`
- 左侧圆形返回按钮：使用 `arrow_back` (0xE5C4) 图标替代 `close` 叉叉
- 点击返回按钮触发 `VIDEO_OSD_EXIT`，退出播放器并返回视频列表
- 文件名移到返回按钮右侧，最大宽度增加到 840px；保留中文 fallback 和
  超长省略号
- 顶部栏与底部 OSD 同步显示/隐藏，返回按钮按下时显示按压高亮
- 触摸优先级：
  - 左上角返回按钮优先于左侧音量手势
  - 顶部栏空白区域消费触摸，不触发音量/亮度手势或底部控件
  - 顶部栏下方的左侧 60px 音量手势保持可用
- UI 标题文件最大宽度由 500 调整为 840（`VIDEO_TITLE_MAX_W` /
  `OSD_TITLE_MAX_W`），文件格式不变

## 底部 OSD 重排

- 移除底部的文件名和退出叉叉
- 顶部信息行：播放/暂停状态 + 当前时间（左）、分辨率（中）、总时长（右）
- 中间：全宽 8px 进度条不变
- 底部控制行重新对称排版：
  - 音量状态胶囊 `x=72`
  - `-10s` / 播放/暂停 / `+10s` 居中，中心 `x=440 / 512 / 584`
  - 亮度状态胶囊 `x=844`
- 高度保持 `OSD_H=160`、卡片 `960×132` 不变

## 左右竖向 HUD

第二块 HUD overlay plane 由 `400×64` 横向胶囊改为 `84×232` 竖向胶囊：

- 音量固定在左侧 `x=16`
- 亮度固定在右侧 `x=screen_w - 84 - 16`（1024×600 时为 `x=924`）
- 垂直位置居中在顶部栏和底部 OSD 之间：
  - `y = (min_y + max_y) / 2`
  - 1024×600 时 `y=148..380`，与顶部栏和底部 OSD 卡片均不重合
- 内部布局：顶部图标、中间竖向进度条（从下往上填充）、底部百分比
- 保留 30px 触发阈值、1.5 秒显示时间、点其他区域提前关闭
- 调整 canvas 裁剪高度，修复竖向 HUD 高度超过底部 OSD 的 160px 时下半部分
  和百分比被裁掉的问题

## 资源

- `tools/gen-osd-assets.py`：
  - 新增 `arrow_back` (0xE5C4)
  - 移除不再使用的 `close` (0xE5CD)
- 重新生成 `osd_assets.c` / `osd_assets.h`

## 串口日志

```text
osd: plane <id> crtc <id> 1024x160 fb <a>/<b>
osd: top plane <id> 960x60 at 32,14 fb <a>/<b>
osd: hud plane <id> 84x232 fb <a>/<b>
```

顶部 plane 不可用时打印 `osd: no top overlay plane, filename bar disabled`；
侧边 HUD plane 不可用时打印 `osd: no side HUD overlay plane, indicator
fallback enabled` 并回退到原有单 plane 左右面板。

## 构建结果

- `mp4play` 149,124 B
- `handheld-ui` 8,783,780 B
- `rootfs.squashfs` 6,987,776 B
- 7MiB 余量 352,256 B

## 验证

已完成：

- 宿主渲染检查：
  - 顶部栏：返回箭头 + 中文长文件名（840×28 掩码），按钮与文字不重叠
  - 新底部布局：信息行、进度条、音量胶囊左 / 播放控制居中 / 亮度胶囊右
  - 左侧竖向音量 HUD：`x=16, y=148..380`，含图标、竖向进度条和百分比
  - 右侧竖向亮度 HUD：`x=924, y=148..380`
  - 整屏组合：顶部栏、底部 OSD、左右 HUD 互不重叠
- 宿主输入测试：
  - 首次绘制同时提交底部 OSD 与顶部栏 plane
  - 顶部栏空白触摸被忽略
  - 左上角返回按钮触发 EXIT，不被左侧音量手势抢占
  - 左侧音量手势显示左侧竖向 HUD，底部 OSD 和顶部栏保持可见
  - 右侧亮度手势显示右侧竖向 HUD
  - HUD 1.5 秒超时只关闭 HUD plane
  - 点击非边缘区域只关闭 HUD
  - OSD 隐藏时只显示侧边 HUD，不显示顶部栏/底部 OSD
  - 无第二块 overlay plane 时的原单 plane 手势回归测试通过
- 目标构建：`handheld-ui`、`vdec-selftest` 构建通过
- 完整镜像构建通过
- rootfs 属主为 root/root
- `sysimage-nor.img` 分区魔数检查通过

待实机确认：

1. 串口出现 `osd: top plane ...` 和 `osd: hud plane ...`，三块 overlay 正常
2. 顶部栏返回按钮退出到视频列表，顶部文件名中文显示和省略号正常
3. 底部新布局信息、进度条和按钮对齐，无重叠
4. 左侧音量/右侧亮度竖向 HUD 位置正确，不遮挡顶部栏和底部 OSD
5. 顶部栏空白/返回按钮不会误触发音量手势
6. 四块 plane（视频 + 底部 OSD + 顶部栏 + 侧边 HUD）同屏无闪烁或 CMA 失败

## 回滚

1. 恢复底部 OSD 原布局和底部关闭叉叉
2. 删除顶部栏 plane、文件名/返回按钮绘制和触摸逻辑
3. 恢复 HUD 为原横向 `400×64` 方案或单 plane 面板
4. 恢复 `close` 图标、移除 `arrow_back`，重新生成 `osd_assets.c/h`
5. 标题最大宽度恢复为 500
6. 重新构建 `handheld-ui`、`vdec-selftest` 和完整镜像
