# 变更记录 2026-12-17：OSD 合并为单块全屏半透明层与圆弧连接

- 日期：2026-12-17
- 主题：音量/亮度/顶部/底部 OSD 合并到一块全屏 ARGB 层，透明度更低，侧轨与上下使用圆弧连接
- 关联包：`package/vdec-selftest`、内核配置
- 后续：视觉布局已重构为悬浮圆角卡片 + 独立竖向胶囊，去掉满屏边框和贯穿侧轨；
  见 [2026-12-18-floating-osd-redesign](2026-12-18-floating-osd-redesign.md)
- 前置记录：[2026-12-17 手机播放器式交互与透明度](2026-12-17-mobile-osd-interaction.md)

## 改动

### 单一全屏 ARGB overlay

- 删除三块独立 overlay plane（底部 OSD / 顶部栏 / 侧边 HUD）和 XRGB 逻辑。
- 改为唯一一块 `1024×600 ARGB8888` overlay plane，使用两层全屏 dumb buffer。
- 所有 OSD 元素共享同一透明层，不再受 sun4i 最多 1 个 alpha plane 的限制。
- 串口日志改为：

```text
osd: unified plane <id> crtc <id> 1024x600 fb <a>/<b> size 4915200
```

### CMA 调整为 20 MiB

- `board/allwinner/suniv-f1c100s/linux.defconfig`：
  - `CONFIG_CMA_SIZE_MBYTES=16` → `20`
- 全屏双层 dumb buffer 约 4.69 MiB；相比三块小 plane 增加约 2.8 MiB CMA。
- 内核已重新构建，普通内存仍约 32 MiB。
- 已确认 `output/build/linux-5.4.99/.config` 为 `CONFIG_CMA_SIZE_MBYTES=20`。

### 统一透明度

- 所有 OSD 部分共享同一玻璃渐变：
  - `GLASS_TOP = 0x9a1b202b`（约 60% 不透明）
  - `GLASS_BOTTOM = 0x8510131a`（约 52% 不透明）
  - 比之前底部 OSD 的 75% → 66% 更透明
- 边框 `GLASS_BORDER = 0x55ffffff`，阴影减轻。
- 数字/时间/百分比和顶部文件名增加轻微深色阴影，保证亮色视频上清晰。
- 亮色（`#d8d8d8`）和暗色（`#202020`）宿主视频背景渲染检查通过。

### 上下 OSD 与左右轨圆弧连接

- 顶部栏和底部 OSD 使用全宽贴边玻璃带：
  - 顶部 `y=0..63`，高 64px
  - 底部 `y=440..599`，高 160px
- 调节时按手势方向展开对应侧轨：
  - 音量：左侧轨宽 84px
  - 亮度：右侧轨宽 84px
- 侧轨从顶部栏底边 `y=64` 延伸到底部 OSD 顶边 `y=440`，与上下玻璃带共享
  同一渐变；连接处使用半径 `RAIL_CONNECT_R=36` 的内凹圆弧，形成连续框架。
- 轨内仪表（图标/竖向进度条/百分比）保持原 84×232 布局，居中在约
  `y=136..368`。
- 轨的内边缘绘制 1px 描边及上下圆弧轮廓。
- 松手后侧轨保留 1.5 秒再收起；若手势触发时 OSD 原本隐藏，则临时渲染
  顶部栏 + 底部 OSD + 侧轨组成的完整连接框架，1.5 秒后恢复隐藏。
- 点击任意非控件区域仍按手机播放器逻辑隐藏全部 OSD；按钮、进度条、返回
  按钮行为不变。

### 渲染与双缓冲

- 全屏中心视频区域保持透明，只在四个互不重叠的槽位绘制：
  - 顶部槽 `1024×64`
  - 底部槽 `1024×160`
  - 左侧轨槽 `120×376`（84px 轨 + 36px 圆弧过渡）
  - 右侧轨槽 `120×376`
- 记录每次提交改动的 dirty rect：
  - 局部更新前把未重绘区域的上一帧 dirty rect 从 front 同步到 back
  - 只重绘需要更新的槽位（例如时间变化只重画底部）
  - 全量显示时只清四个槽位，不清整个全屏 buffer
  - 避免每 30ms 清空 2.4 MiB 全屏内存，保持触摸拖动响应
- plane 隐藏/显示通过 `drmModeSetPlane()` 启用或禁用；`osd_draw()` 同时处理
  全量显示、局部更新、侧轨切换清理和隐藏。

## 构建结果

- `mp4play` 149,124 B
- `handheld-ui` 8,783,780 B
- `rootfs.squashfs` 6,987,776 B
- 7MiB 余量 352,256 B
- `kernel.itb` 4.2M（含 CMA 20MiB 配置）

## 验证

已完成：

- 宿主全屏渲染（直接调用统一 `osd_draw` 双缓冲路径）：
  - 顶部 + 底部 OSD（约 60%→52% 透明），暗/亮背景可读
  - 左侧音量轨与上下 OSD 圆弧连接
  - 右侧亮度轨与上下 OSD 圆弧连接
  - 轨收起后槽位恢复全透明，顶部/底部正常
- 宿主输入/缓存测试：
  - 首次全屏绘制、点击显示/隐藏 plane
  - 顶部返回按钮退出
  - 底部 OSD 显示时音量/亮度手势并展开对应侧轨
  - 侧轨 1.5 秒超时只收起侧轨，顶部/底部保持
  - 左右轨切换时清理旧侧槽位
  - OSD 隐藏时手势临时显示完整连接框架，超时后隐藏 plane
  - 单击隐藏全部 OSD；仅临时 HUD 时单击不重新显示 OSD
  - 播放按钮和进度条操作保持 OSD 可见
  - 双缓冲 dirty rect 同步后槽位无残留
- 内核重建：`CONFIG_CMA_SIZE_MBYTES=20` 已写入构建配置并生成新 `kernel.itb`
- `vdec-selftest`、完整镜像构建通过
- rootfs 属主为 `root/root`
- `sysimage-nor.img` 分区魔数检查通过

待实机确认：

1. 串口出现 `osd: unified plane ... size 4915200`，无 dumb buffer/CMA 分配失败
2. 1024×600 播放、seek hold、720p 在 CMA 20MiB 下正常
3. 顶部/底部 OSD 与左右侧轨圆弧连接效果、透明度和文字可读性
4. 手势展开/收起侧轨无撕裂、无明显重绘卡顿
5. OSD 隐藏时手势临时显示完整框架，1.5 秒后恢复隐藏
6. 单击显示/隐藏、返回、播放、seek 交互正常

## 回滚

1. 将 `CONFIG_CMA_SIZE_MBYTES` 恢复为 16，并重新构建内核
2. 恢复三块 overlay plane（底部 ARGB、顶部/侧边 XRGB）实现
3. 恢复 `2026-12-17-mobile-osd-interaction.md` 中的触摸/渲染逻辑
4. 重新构建 `vdec-selftest` 和完整镜像
