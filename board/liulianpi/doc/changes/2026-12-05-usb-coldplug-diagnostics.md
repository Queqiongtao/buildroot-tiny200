# 变更记录 2026-12-05：USB 预插冷启动枚举诊断

## 现象与本轮目标

交接清理版本实机已能在手动拔插后识别 `0bda:0179`，绑定 `r8188eu` 并创建
`wlan0`。但开机前插入时仍然失败：启动约 4–7 秒出现设备号 2–5 的四次高速
枚举尝试和一次 `attempt power cycle`，没有描述符/地址错误或最终失败日志。
用户确认约 47 秒后的成功识别来自手动拔插，不能据此认为冷启动已修复。

源码中有一条待确认的路径：`musb_urb_enqueue()` 在软件 Host 或 `is_active`
未成立时直接返回 `-ENODEV`；usbcore 的多处枚举错误日志恰好会过滤该返回码。
这能解释现象，但现有日志不足以确认返回码及其来源。本轮交付诊断内核，
保留原有角色、会话、重试与 URB 拒绝逻辑，暂不强制设置 `is_active=1`。

## 改动与边界

新增 `board/allwinner/suniv-f1c100s/patch/linux/0026-suniv-usb-coldplug-enumeration-diagnostics.patch`：

- `sunxi.c` 仅对 `allwinner,suniv-f1c100s-musb` 打开诊断并初始化计数器。
- `musb_core.c/.h` 在启动前后，以及 RESUME、SESSREQ、VBUSERROR、SUSPEND、
  CONNECT、DISCONNECT、RESET 中断处理前后记录软件 Host、`is_active`、OTG 状态、
  根端口状态和 POWER/DEVCTL。中断事件使用 ISR 已读取的状态值；不额外读取或
  清除中断状态。`irq=00` 在非中断日志中只是占位，不表示未发生过中断。
- `musb_host.c` 在现有 URB 拒绝分支记录 `ret=-19`、设备号、端点、管道类型、
  方向和控制请求字段。只在控制管道解码 setup_packet。
- `musb_virthub.c` 记录根端口挂起/恢复、恢复完成及根断开，覆盖中断之外的
  `is_active` 更新路径。
- `usb/core/hub.c/.h` 仅对上述控制器的根 hub 端口记录初次 reset、64 字节描述符
  原始返回码、后续 reset、设置地址、8 字节/完整描述符、初始化结果和失败尝试结果。
  原来被过滤的 `-ENODEV` 也会打印。`attempt` 从 1 开始表示外层枚举尝试；
  同一 attempt 下可能有多次描述符读取或设置地址，返回码保持调用原值。

所有新日志以 `USB enum:` 开头。MUSB 启动、IRQ-before、IRQ-after、URB、根端口
各类最多 16 条（URB 每次另有一条请求详情）；usbcore 每个阶段最多 16 条。
计数达到上限后停止该类日志，不会因 printk 限流窗口重开而再次输出。
日志默认受现有内核控制台设置影响；串口打印会改变启动时序，因此单次成功不能
独立证明问题消失。此次不修改 U-Boot、DTS、Wi-Fi 启动脚本或物理供电配置。

当前 DTB 没有 `usb0_vbus-supply`，故 `attempt power cycle` 不能证明实际 USB 5V
已经断开再接通；强制逻辑 VBUS 同样不等于测量或切断电压。这是诊断限制，
尚不是已证实的故障原因。

## 构建、交付与校验

保持现有配置，补丁须通过重新解包应用：

```sh
output/host/bin/host-make linux-dirclean
output/host/bin/host-make -j4 linux
```

随后通过完整构建的 post-image 生成含新 zImage 的 FIT/NOR 镜像。
上轮产物保存在 `output/usb-coldplug-diagnostics/baseline/`，其 SHA-256 记录在
`baseline-SHA256SUMS`。本轮构建日志、补丁检查结果、镜像校验结果与可单独烧录的
`kernel.itb` 收录在 `output/usb-coldplug-diagnostics/`。

主机校验应确认：0026 实际应用、修改后的源码与预期一致、内核编译/链接通过、
诊断字符串进入 vmlinux、FIT 数据及 CRC32 与独立 zImage/DTB 匹配、DTB 仍为
host、FIT 不超过 5MiB、U-Boot 未变化、rootfs 属主/BusyBox setuid 正确、
Wi-Fi 模块与固件保留。校验完成状态以同目录 `validation-report.txt` 为准。

## 目标板一次性取证

当前板上已有交接清理版 U-Boot 和 rootfs，本轮只需更新 `kernel` 分区。
在 U-Boot 串口执行：

```sh
run nor_dfu_info
dfu 0 sf 0:0
```

在宿主机项目根目录执行：

```sh
dfu-util -l
dfu-util -a kernel -D output/usb-coldplug-diagnostics/kernel.itb
```

更新成功后断电。保持同一 Wi-Fi 插在板上，重新上电，并保持不拔插。
保存从 U-Boot 到用户态的完整串口日志，启动约 20 秒后逐条执行：

```sh
dmesg
lsusb
usb-host-check
ip link
```

优先查看首次 `USB enum:` 返回码；若出现 `urb-reject`，关联相邻的 `host`、
`active` 和启动/中断/根端口日志，确定首次失效事件。如果没有拒绝日志，
按描述符、地址或 reset 的实际返回码继续定位，不能预设一定是活动状态错误。

这次取证完成前不需要重复切换 ID、手动写寄存器或调整 Wi-Fi 服务超时。
后续功能修复应以该日志为依据；最终验收为连续五次预插冷启动自动出现网卡，
再回归热插拔和 U 盘枚举。

## 回滚

本轮仅更新 kernel 时，烧回 `output/usb-coldplug-diagnostics/baseline/kernel.itb`
即可恢复上轮内核。源码回滚只删除新增 0026 补丁，然后重新解包构建 Linux/FIT；
保留前一轮 U-Boot 交接补丁及 0025 诊断。此次不自动烧录目标板。

## 本轮主机验证结果

已完成 Linux 干净构建、完整镜像生成及 rootfs.tar 重新生成，命令均返回 0。
0026 应用后的 7 个文件与审查源码一致，checkpatch 为 0 errors / 0 warnings。
实际 zImage 解压后含新增诊断，FIT 内核/DTB 数据与 CRC32 校验通过，
DTB 与 U-Boot 均与上一版逐字节一致。新旧 rootfs 中的 `r8188eu.ko` 也逐字节
一致，vermagic 相同，因此本次可只更新 kernel。rootfs 的 root 属主、
BusyBox setuid 及 Wi-Fi 固件保留检查均通过。

本轮 `kernel.itb` 为 4350692 字节，低于 5MiB 分区，SHA-256：

```text
bf005a63a32083b247e166a5e38c22d41d88aa48b08dc569b7e0faa7c931e76f
```

16MiB NOR 镜像分区内容校验通过；FIT 尾部仅有 740 字节未使用填充空间
在 NOR 中由 0 变为擦除值 0xFF，所有有效 FIT 数据一致。
完整报告见 `output/usb-coldplug-diagnostics/validation-report.txt`。
实机冷启动取证仍待执行；本轮未烧录设备，尚未证明冷启动故障已修复。
