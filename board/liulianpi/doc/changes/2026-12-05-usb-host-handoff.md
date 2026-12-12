# 变更记录 2026-12-05：USB Host 交接清理与硬件状态诊断

## 问题与证据

实机在 `dr_mode = "host"` 下仍不能枚举 U 盘和 RTL8188ETV：
`lsusb` 只有根 hub，MUSB 中断计数为 0，软件状态为 `a_wait_bcon`，
但 `DEVCTL=0x99` 表示 `BDEVICE=1`、`HM=0`、`SESSION=1`。
`POWER=0xE0` 还包含 SOFTCONN，与 Linux 启动路径写入的 `0xA0` 不一致。
这些读数说明角色切换和寄存器读回需要核实，尚不能证明唯一根因。

源码审查确认：

- U-Boot 的 `misc_init_r()` 在自动启动倒计时之前就初始化 Gadget。
  所以完全断电、跳过 DFU 或手动 `run nor_boot` 都不能排除本次 U-Boot 初始化。
- 当前 U-Boot 未启用 `CONFIG_DM_USB_GADGET`，Gadget 注销没有停止 MUSB，
  DFU 退出调用的 `board_usb_cleanup()` 是空操作。
- MUSB 驱动缺少 OS 交接移除标志，进入 Linux 前的选择性设备清理不会调用其
  `.remove()`。原有停止/PHY 退出代码因此没有在这条路径执行。
- `MUSB_HST_MODE()` 只更新软件变量；旧 `usb-host-check` 的 `(host)`
  不能证明硬件 Host 已生效。未连接设备时，也不能单凭 `HM=0` 判定故障。

## 改动

- U-Boot 补丁 `0003-sunxi-musb-quiesce-before-linux.patch`：增加
  `DM_FLAG_OS_PREPARE`；进入 Linux 前清除 SOFTCONN/SESSION，强制 VBUS
  逻辑无效并等待 200ms，再通过原有停止流程释放 PHY、复位和时钟。
  同时覆盖只初始化、尚未启动 DFU 的状态；读回日志在时钟关闭前输出。
- Linux 补丁 `0025-suniv-usb-handoff-diagnostics.patch`：只对 F1C100s
  记录接管初态、PHY ID/VBUS 更新及 POWER/DEVCTL 写后读回。
  每种控制器寄存器写日志最多四次，不读取或清除中断状态寄存器。
  本轮没有修改 Linux 角色选择、会话重启或重试策略。
- `usb-host-check` 新增硬件位解码、固定 Host 的角色不一致提示和版本标识
  `version=usb-host-handoff-1`。保留软件状态，并说明 VBUS 状态只是逻辑值。

补丁位于共享 suniv 目录；U-Boot 清理适用于其中的 sunxi MUSB 驱动，
Linux 新增日志限定 F1C100s。本次目标板为 LiuLianPi，其他板尚未实机验证。

## 构建与产物

补丁必须重新解包后应用，不能只执行 `*-rebuild`。保持当前 Buildroot 配置，依次执行：

```sh
output/host/bin/host-make uboot-dirclean
output/host/bin/host-make -j4 uboot
output/host/bin/host-make linux-dirclean
output/host/bin/host-make -j4 linux
```

更新 rootfs overlay 后重新生成 rootfs 和 sysimage，再运行完整构建。
旧产物及其 SHA-256 保存在 `output/usb-host-handoff/baseline/`。
本轮构建日志、产物校验结果保存在 `output/usb-host-handoff/`。

交付检查包括补丁应用记录、脚本语法及状态判定、rootfs 内脚本、root 属主、
FIT 内核/DTB 与独立产物一致、NOR 布局及 512KiB/5MiB/7MiB 分区边界。

## 更新与实机验收

本次必须更新 U-Boot，单独更新内核无法验证交接修复。
默认更新 `u-boot`、`kernel`、`rom` 三个分区，保留 overlay。
在 U-Boot 串口命令行打开不超时的 NOR DFU：

```sh
run nor_dfu_info
dfu 0 sf 0:0
```

在宿主机项目根目录逐条执行，任一步失败先停止后续更新：

```sh
dfu-util -l
dfu-util -a u-boot -D output/images/u-boot-sunxi-with-spl.bin
dfu-util -a kernel -D output/images/kernel.itb
dfu-util -a rom -D output/images/rootfs.squashfs
```

分区别名来自当前 `nor_dfu_info`；内核别名是 `kernel`，不是 `kernel.itb`。
全部完成后退出 DFU 并复位。也可按现有 FEL 指南更新整包；整包包含空 overlay，
会替换原有持久化设置。本次实施只生成产物，不自动烧写目标板。

检查完整串口启动日志，应出现 U-Boot 的：

```text
USB handoff: before POWER=... DEVCTL=... ISCR=...
USB handoff: quiesced POWER=... DEVCTL=... ISCR=...
```

`quiesced` 读数应满足 SOFTCONN=0、SESSION=0、force_vbus=2。
随后应有 Linux 的 `USB handoff:` 日志，用来核对 ID/VBUS 和 POWER 写后读回。
成功判据是设备实际枚举，不能只看上述日志或 `a_wait_bcon`。

每个场景先插同一个 U 盘，再测试 Wi-Fi：正常经过 DFU 窗口、手动跳过 DFU、
开机前插入、Linux 启动后热插；每个场景至少两次冷启动。

```sh
usb-host-check
cat /proc/interrupts | grep -E 'musb|usb0-id'
lsusb
dmesg | grep -iE 'USB handoff|usb 1-|musb|r8188|8188|firmware'
ip link
```

- U 盘：出现 `usb 1-1` 枚举日志，`lsusb` 新增设备，MUSB 中断增长。
- Wi-Fi：出现网卡 USB ID、驱动绑定和网络接口；再用现有连接工具验证联网。
- 回归：DFU 仍可列出分区和更新固件，系统正常进入用户态。
- 若仍为 `BDEVICE=1` 或 POWER 写后读回不一致，保留完整日志继续定位；
  此时不宣称 USB 已修复，也不把交接残留当作已证实的唯一原因。

## 验证状态与回滚

本轮主机验证已完成：

- U-Boot、Linux 及完整系统镜像构建通过；两个新补丁的应用记录、链接后的日志字符串均已确认。
- 诊断脚本通过语法检查，以及角色不一致、等待连接、Host 活动、会话未启动、
  Peripheral 和寄存器读取失败六种模拟场景。
- FIT 内核/DTB 与独立产物一致，DTB 保持固定 Host；rootfs 中的新脚本、驱动、
  固件、root 属主和 BusyBox setuid 权限均已确认。
- U-Boot 为 434562 字节、FIT 为 4350668 字节、rootfs 为 5283840 字节，
  均在对应分区内；NOR 镜像为 16MiB，分区内容与偏移校验通过。
  genimage 会将 FIT 尾部稀疏空洞中的 716 字节零填充保留为擦除值 `0xFF`；
  差异全部位于结构与字符串表之后的未使用空间，FIT 属性、内核和 DTB 完全一致。

详细记录见 `output/usb-host-handoff/validation-report.txt`，产物校验和见同目录
`SHA256SUMS`。实机枚举及 DFU 更新回归仍待目标板验收，尚未自动烧写。
回滚时使用 baseline 中对应的 U-Boot、kernel 和 rootfs 三个旧产物。
源码回滚删除本次新增的两个补丁、恢复诊断脚本，然后重新解包构建。

## 后续实机结果

交接清理版已在手动拔插后识别 `0bda:0179`，绑定 `r8188eu` 并创建 `wlan0`。
开机前插入仍未成功枚举；启动日志有四次高速枚举尝试，因此不能把热插拔成功
作为冷启动验收通过。后续实施见
[USB 预插冷启动枚举诊断](2026-12-05-usb-coldplug-diagnostics.md)，该轮仅需更新
诊断内核，保留本轮 U-Boot 与 rootfs。
