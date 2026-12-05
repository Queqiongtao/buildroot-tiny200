# 变更记录 2026-12-04：USB Host PE2/OTG 修复

- 日期：2026-12-04
- 主题：让 F1C100s USB0 通过 PE2 判断 Host/Device，修复 U 盘和 8188ETV 不枚举
- 相关改动：
  - `board/liulianpi/f1c100s/devicetree/linux/devicetree.dts`
  - `board/allwinner/suniv-f1c100s/rootfs/usr/bin/usb-host-check`
  - `board/liulianpi/doc/changes/2026-12-04-usb-wifi-rtl8188etv.md`
  - `package/handheld-ui/doc/05-build-flash-debug.md`

> 2026-12-05 修正：OTG 模式在没有 gadget driver 时 `musb_start()`
> 不会执行，MUSB 会停在 `b_idle`。最终配置改为
> `dr_mode = "host"` 并保留 PE2，详见
> `2026-12-05-usb-host-musb-start.md`。

## 现象

- 插入 U 盘或 RTL8188ETV 后，`lsusb` 只有 `Bus 001 Device 001: ID 1d6b:0002`
- `dmesg` 没有 `usb 1-1: new ... device`
- `cat /sys/devices/platform/soc/1c13000.usb/musb-hdrc.1.auto/mode` 为 `a_wait_bcon`
- PE2 实测为 0，`force_id=2`、`id_status=0`、`vbus_status=1`

## 原理图与 PE2

Type-C 座 J4 的 CC 电路：

```text
VCC_3V3
   │
  R20 51K
   │
   ├──── CC1 (A5)
   ├──── PE2
   └──── R21 0R ──── CC2 (B5)
```

- R20 51K 是 Type-C Source 的 Rp 上拉，不是下拉。
- R21 0R 短接 CC1/CC2，保证正反插都能工作。
- 没插设备时 CC/PE2 为高；插 sink 时被 Rd 拉低，PE2=0。
- F1C100s 的 USB0 OTG ID 是 PE2，因此 PE2 低 = Host，PE2 高 = Device。

## 根因

原 DTS 使用：

```dts
&usb_otg {
	dr_mode = "host";
	status = "okay";
};
```

`dr_mode = "host"` 会让驱动绕过 PE2，只靠 PHY 的 force 位。
虽然 MUSB 状态显示 `a_wait_bcon`，但 Host 数据通路没有按 PE2
真正切换，导致 U 盘和 WiFi 网卡都不枚举。

## 修复

```dts
&usb_otg {
	dr_mode = "otg";
	status = "okay";
};

&usbphy {
	usb0_id_det-gpios = <&pio 4 2 GPIO_ACTIVE_HIGH>; /* PE2 */
	status = "okay";
};
```

这样 PHY 驱动会读 PE2：PE2=0 切 Host，PE2=1 切 Device。
保留 `CONFIG_USB_MUSB_DUAL_ROLE=y`，OTG 模式依赖它。

同时新增 `/usr/bin/usb-host-check`，串口运行可打印 PE2、ISCR
各状态位和 MUSB mode，方便现场判断角色。

## 验证

烧录后插入 U 盘：

```sh
usb-host-check
lsusb
dmesg | grep -i usb
```

预期：

```text
PE2=0 (host)
musb_mode=a_host (host)
usb 1-1: new high-speed USB device
```

U 盘识别后再插 8188ETV：

```sh
dmesg | grep -i r8188eu
ip link
```

预期出现 `wlan0`。如果开机时网卡未插，插上后执行
`/etc/init.d/S98wifi restart`。

## 回滚

将 DTS 改回 `dr_mode = "host"` 并删除 `usb0_id_det-gpios` 即可。

## 参考

- F1C100s USB PHY binding：`usb0_id_det-gpios = <&pio 4 2 GPIO_ACTIVE_HIGH>`
- 同类配置：`sun8i-v3s-licheepi-zero.dts` 使用
  `dr_mode = "otg"` + `usb0_id_det-gpios`
