# 变更记录 2026-12-05：USB Host 控制器启动修复

> 后续实测：改为 `host` 后仍未枚举，`a_wait_bcon` 仅表示软件等待状态，
> 不能作为硬件 Host 或 Wi-Fi 修复成功的依据。交接清理缺口与后续诊断见
> [USB Host 交接清理与硬件状态诊断](2026-12-05-usb-host-handoff.md)。

- 日期：2026-12-05
- 主题：修复 `dr_mode = "otg"` 下 MUSB 不启动、U 盘/8188ETV 仍不枚举
- 相关改动：
  - `board/liulianpi/f1c100s/devicetree/linux/devicetree.dts`
  - `board/liulianpi/doc/changes/2026-12-04-usb-host-pe2-otg.md`
  - `board/liulianpi/doc/changes/2026-12-04-usb-wifi-rtl8188etv.md`
  - `package/handheld-ui/doc/05-build-flash-debug.md`

## 现象

2026-12-04 的 `dr_mode = "otg"` + PE2 配置烧录后：

```text
gpio-130 (usb0_id_det) in lo IRQ
extcon USB=1, USB-HOST=1
musb_mode=b_idle
```

PHY 已经识别到 PE2 低电平，extcon 也已经是 Host，但 MUSB 停在
`b_idle`，U 盘和 8188ETV 仍不枚举。

## 根因

`drivers/usb/musb/musb_virthub.c`：

```c
static int musb_has_gadget(struct musb *musb)
{
#ifdef CONFIG_USB_MUSB_HOST
	return 1;
#else
	return musb->port_mode == MUSB_HOST;
#endif
}
```

当前内核没有开 `CONFIG_USB_MUSB_HOST`，而 `dr_mode = "otg"` 让
`musb->port_mode = MUSB_OTG`。在没有 gadget driver 的情况下，
`musb_has_gadget()` 返回 false。根 hub 上电时：

```c
if (!hcd->self.is_b_host && musb_has_gadget(musb))
	start_musb = true;
...
if (start_musb)
	musb_start(musb);
```

`musb_start()` 不会被调用，于是：

- `sunxi_musb_enable()` 不执行
- `SUNXI_MUSB_FL_ENABLED` 不置位
- `sunxi_musb_work()` 直接返回
- MUSB 一直停在 `b_idle`

所以 PHY/extcon 是 Host，但控制器没有启动。

## 修复

DTS 改为：

```dts
&usb_otg {
	dr_mode = "host";
	status = "okay";
};

&usbphy {
	usb0_id_det-gpios = <&pio 4 2 GPIO_ACTIVE_HIGH>; /* PE2 */
	status = "okay";
};
```

- `dr_mode = "host"` 让 `musb->port_mode = MUSB_HOST`
- `musb_has_gadget()` 返回 true（即使没开 `CONFIG_USB_MUSB_HOST`）
- 根 hub 上电时调用 `musb_start()`，控制器启动
- `usb0_id_det-gpios` 保留，用来把 PE2 配成 `gpio_in`

## 验证

```sh
usb-host-check
lsusb
dmesg | grep -i usb
```

预期：

```text
PE2=0 (host)
musb_mode=a_wait_bcon (host)
```

插 U 盘后 `musb_mode=a_host`，`lsusb` 出现 `usb 1-1` 设备。
U 盘识别后再插 8188ETV，检查 `dmesg | grep -i r8188eu` 和
`ip link` 是否出现 `wlan0`。

## 回滚

把 `dr_mode` 改回 `"otg"` 即可回到 2026-12-04 的配置，但该配置在
没有 gadget driver 时无法启动 Host 控制器。

## 参考

- `drivers/usb/musb/musb_virthub.c`：`musb_has_gadget()` 与
  `USB_PORT_FEAT_POWER` 的 `musb_start()` 条件
- 论坛同类配置使用 `dr_mode = "otg"` + `g_cdc` gadget，gadget 启动时
  会调用 `musb_start()`；本板不需要 gadget，因此改用 host 模式
