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

- 文件页搜索框未接输入法
- 文件页分类胶囊（全部/图片/视频/文档/音频）只是视觉占位
- 文件行没有打开/预览行为
- 电池状态是固定图标
- 背光亮度是“未接入”
- 音乐、照片、视频是占位页
- 没有控制中心

## WiFi

- 当前支持 RTL8188ETV（`0bda:0179`）和 WPA/WPA2 PSK
- 不支持 WPA3/Enterprise、AP 模式、WiFi 扫描页面
- 密码只能通过串口 `wifi-connect` 或编辑 `/etc/wpa_supplicant.conf` 配置
- 未配置网络时只加载驱动并显示“未连接”
- 驱动使用内核 5.4 staging `r8188eu`，稳定性需实机验证
- USB Host 依赖板子 VBUS 供电；`lsusb` 不出现设备时先查硬件
- 增加 WiFi 固件、wpa_supplicant、iw 后 rootfs 余量约 2.0MB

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
