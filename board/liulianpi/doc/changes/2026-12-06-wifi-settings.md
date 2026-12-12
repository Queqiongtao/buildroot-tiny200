# 2026-12-06：设置页 WiFi 扫描、密码输入与多网络保存

用户已确认预插 RTL8188ETV 后复位可以识别；本次在此基础上接入现有 LVGL 设置页。
点击 SSID 后输入密码连接，支持开关、刷新、状态、多个网络记忆、自动重连、修改密码和忘记网络。

独立 `wifi-manager` 通过 libwpa_client 管理 supplicant（含 WEXT 回退）及 DHCP。
UI 读取缓存，不在触摸线程执行扫描。临时 profile 认证成功后才保存，失败不会覆盖旧密码。
旧配置迁移保留 network 块；保持 overlay 即保留网络记忆。

实现、期限、支持范围、测试与更新/回滚操作见
[handheld-ui WiFi 文档](../../../../package/handheld-ui/doc/10-wifi.md)。

交付：`output/wifi-ui/rootfs.squashfs`，更新 `rom`。构建前镜像保存在
`output/wifi-ui-baseline/rootfs.squashfs`；校验报告在 `output/wifi-ui/validation-report.txt`。
当前 U-Boot/kernel 保持；整片 NOR 写入会影响 overlay，使用 rom 分区更新。

后台状态机测试、真实 supplicant 配置 round trip、无显示器 LVGL 深浅主题及页面生命周期测试
和镜像静态检查属于软件验证。板上扫描、无线认证、DHCP、触摸、预插复位以及完全断电冷启动
需要实机验收；用户现有复位枚举结果不能替代完整功能验收。
