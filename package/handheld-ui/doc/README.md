# handheld-ui 技术文档

本目录记录 LiuLianPi 掌上终端 `handheld-ui` 应用的结构、运行流程、UI 组织、
资源生成和调试方法。文档面向需要修改界面、增加页面、排查启动/显示问题或重新
生成资源的开发者。

> 代码是最终事实来源。布局常量、字体名称、资源尺寸发生变化时，应同步更新本目录
> 和 `board/liulianpi/doc/changes/` 下对应变更记录。

## 快速预览

![首页深色](images/hyperos-home-dark.png)

![首页第二页](images/hyperos-home-page2-dark.png)

![首页浅色](images/hyperos-home-light.png)

![设置深色](images/hyperos-settings-dark.png)

![关于深色](images/hyperos-about-dark.png)

## 快速事实

| 项目 | 内容 |
| --- | --- |
| 屏幕 | 1024×600，RGB565 |
| UI 框架 | LVGL 9.6.0 |
| 显示后端 | DRM/KMS `/dev/dri/card0`，失败回退 `/dev/fb0` |
| 输入 | evdev `/dev/input/event0`，GT911 |
| 主进程 | 单进程、单线程 LVGL 循环 |
| 应用模型 | 编译期静态模块，每图标一个 `apps/<id>/` 目录 |
| 目标二进制 | `/usr/bin/handheld-ui` |
| 启动脚本 | `/etc/init.d/S99ui` |
| 守护进程 | `ui-supervisor`（shell） |
| 资源 | 字体、壁纸、图标全部编译进二进制 |
| 配置 | `/root/.handheld-ui.conf` |
| 时间 | `/root/.hwclock` |
| SD 卡 | `/mnt/sd` |
| WiFi | RTL8188ETV / `wlan0` / `wpa_supplicant` |

## 阅读顺序

1. [整体架构](01-architecture.md)
   - 包结构、组件关系、代码地图、关键常量
2. [启动与运行](02-boot-and-runtime.md)
   - `S99ui → ui-supervisor → handheld-ui`、DRM/fbdev 回退、evdev、主循环
3. [UI 流程](03-ui-flow.md)
   - 首页、3×2 分页、导航栈、页面生命周期、定时器
4. [资源与字体](04-assets-and-fonts.md)
   - MiSans/Material Symbols、壁纸、150px 图标、生成脚本
5. [构建、烧录与调试](05-build-flash-debug.md)
   - 构建命令、烧录、串口调试、sysmon、常见问题
6. [配置与存储](06-config-and-storage.md)
   - `.handheld-ui.conf`、`.hwclock`、SD 卡和文件页
7. [新增页面](07-adding-a-page.md)
   - 新页面/新应用的完整接入步骤
8. [许可证](08-licenses.md)
   - MIT、MiSans、Material Symbols
9. [已知问题](09-known-issues.md)
   - 占位功能、性能限制、待整理项
10. [设置页 WiFi](10-wifi.md)
    - 扫描、连接、密码框与独立管理进程
11. [应用模块架构](11-app-architecture.md)
    - 每图标一目录、app 契约、依赖规则、引擎边界

## 图表

Mermaid 源文件在 `diagrams/`：

- [architecture.mmd](diagrams/architecture.mmd)
- [boot-flow.mmd](diagrams/boot-flow.mmd)
- [ui-navigation.mmd](diagrams/ui-navigation.mmd)
- [asset-pipeline.mmd](diagrams/asset-pipeline.mmd)

## 相关文档

- [包入口说明](../README.md)
- [HyperOS 4 风格变更记录](../../../board/liulianpi/doc/changes/2026-12-03-handheld-ui-hyperos4.md)
- [USB WiFi RTL8188ETV 变更记录](../../../board/liulianpi/doc/changes/2026-12-04-usb-wifi-rtl8188etv.md)
- [调试日志总开关变更记录](../../../board/liulianpi/doc/changes/2026-12-04-debug-log-switch.md)
- [构建、校验与烧录](../../../board/liulianpi/doc/build/build-and-verify.md)
- [GT911 触摸接入](../../../board/liulianpi/doc/changes/2026-12-02-gt911-touch.md)
- [文档总索引](../../../board/liulianpi/doc/README.md)

- [2026-12-06：设置页 WiFi 扫描、连接与多网络保存](10-wifi.md)
- [2026-12-12：应用模块化架构](11-app-architecture.md)
