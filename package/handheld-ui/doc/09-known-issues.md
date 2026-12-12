# 09 已知问题与限制

## 视觉与渲染

- 没有实时高斯模糊、折射或光场；玻璃效果是预合成壁纸 + 实色渐变卡片的近似
- 首页图标是 150px ARGB8888 位图，分页滑动时 6 个图标同时重绘，F1C100s 上
  可能出现低于 20fps 的情况
- 如果 FPS 不足，优先考虑：
  - 缩小图标到 144/140
  - 减少前景阴影层
  - 降低壁纸细节
  - 用 RGB565A8 替代 ARGB8888
- 图标阴影是独立小图，不随主题变色；当前统一使用中性黑阴影

## 功能占位

- 文件页只支持目录浏览，点击文件没有打开/预览行为
- 文件页没有搜索和分类过滤；类别只通过行内图标和副标题区分
- 电池状态是固定图标
- 背光亮度是“未接入”
- 音乐、照片仍为占位页
- 视频已接入 SD 卡列表、OSD 播放/暂停、seek、±10 秒和退出；暂停保留最后一帧
- 视频 OSD 依赖 DRM overlay plane 和 ARGB8888，需要实机确认平面能力
- 视频 seek 会重建 V4L2/DPB，连续高频 seek 需观察 CMA 和恢复时间
- 视频只支持 H.264 + AAC MP4；不支持 1080p 实时、HEVC/VP9/AV1
- 没有控制中心
- 应用是编译期静态模块，没有动态插件；`APP_TAKEOVER` 目前只接入了视频
- 应用注册表顺序、源文件和图标都需要手工同步，尚未提供按图标裁剪的 Kconfig

## WiFi

- 支持 RTL8188ETV（`0bda:0179`）、可见开放网络和 WPA/WPA2 PSK。
- 不支持 WEP、仅 WPA3、Enterprise、AP 模式、隐藏网络新增、中文输入法或门户认证检测。
- 中文 SSID 使用 MiSans 18px 2bpp 字库回退；非 UTF-8/控制字节显示为转义文本，身份仍使用原始字节。
- 驱动使用内核 5.4 staging `r8188eu`，连接和 DHCP 稳定性需实机验证。
- 用户已验证预插网卡复位后可枚举；本次修改没有进一步验证完全断电冷启动。
- 本次 rootfs 大小和余量见交付校验报告；超过 7MiB 时禁止刷入 rom。

## 交互限制

- 界面内没有退出入口，这是刻意设计；停止 UI 使用
  `/etc/init.d/S99ui stop`
- 首页只允许图标区水平滑动，顶部组件和底部手势条不参与滑动
- 文件列表最多读取 200 项
- 关于页内容超过一屏，需要滚动
- 主题切换会重新创建设置页，滚动位置会重置

## 资源与构建

- `output/assets/gen_assets.py` 目前不在 `package/handheld-ui` 内，属于构建
  产物目录；重新生成资源依赖该目录和 `output/assets/fonts/`
- 字体源文件（MiSans/Material Symbols TTF）也不在包内
- 如果清理了 `output/`，需要重新准备字体和生成脚本才能重做图标/壁纸
- 建议后续把生成脚本和字体源移到 `package/handheld-ui/tools/` 并补 README
- 应用模块目录和依赖规则见 `11-app-architecture.md`；新增/删除应用时同步更新
  `apps/registry.inc`、`handheld-ui.mk`、图标声明和资源
- `handheld-ui.hash` 已从旧的 `LICENSE-OFL.txt` 更新为当前三个许可证文件

## 文档维护

- 布局常量变化时，需要同步更新：
  - `doc/01-architecture.md`
  - `doc/03-ui-flow.md`
  - `doc/04-assets-and-fonts.md`
  - `board/liulianpi/doc/changes/` 对应变更记录
- 字体尺寸/名称变化时，需要同步更新 `doc/04-assets-and-fonts.md`
- 资源生成脚本位置变化时，需要同步更新 `doc/04-assets-and-fonts.md` 和
  `doc/07-adding-a-page.md`

## 调试日志

- sysmon/LVGL user 调试日志默认关闭
- 设置 → 系统 → 调试日志可打开总开关和 LVGL 分类
- `WARN`/`ERROR` 仍然输出，不受调试总开关控制
- 该开关不控制内核 `printk`、USB/DRM 驱动日志、WiFi 服务日志和
  supervisor 退出日志

## 硬件相关

- GT911 触摸依赖 `/dev/input/event0`；打开失败时 UI 能显示但无法点击
- DRM 初始化失败会回退 `/dev/fb0`
- 没有 RTC 时，时间依赖 `/root/.hwclock`，断电后可能不准确
- 音量依赖 `tinymix` 控件名称：
  - `Headphone Playback Volume`
  - `Headphone PA Enable`

## 相关文档

- [02 启动与运行](02-boot-and-runtime.md)
- [04 资源与字体](04-assets-and-fonts.md)
- [05 构建、烧录与调试](05-build-flash-debug.md)
- [06 配置与存储](06-config-and-storage.md)
- [USB WiFi RTL8188ETV 变更记录](../../../board/liulianpi/doc/changes/2026-12-04-usb-wifi-rtl8188etv.md)
- [调试日志总开关变更记录](../../../board/liulianpi/doc/changes/2026-12-04-debug-log-switch.md)
- [构建、校验与烧录](../../../board/liulianpi/doc/build/build-and-verify.md)
