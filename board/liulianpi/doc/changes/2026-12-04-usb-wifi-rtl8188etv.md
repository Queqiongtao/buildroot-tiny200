# 变更记录 2026-12-04：USB WiFi RTL8188ETV 支持

- 日期：2026-12-04
- 主题：启用 USB Host + RTL8188ETV WiFi，并接入 UI 状态
- 相关改动：
  - `board/liulianpi/f1c100s/devicetree/linux/devicetree.dts`
  - `board/allwinner/suniv-f1c100s/linux.defconfig`
  - `board/liulianpi/f1c100s/liulianpi_defconfig`
  - `board/allwinner/suniv-f1c100s/rootfs/etc/init.d/S98wifi`
  - `board/allwinner/suniv-f1c100s/rootfs/usr/bin/wifi-connect`
  - `board/allwinner/suniv-f1c100s/rootfs/usr/bin/wifi-status`
  - `board/allwinner/suniv-f1c100s/rootfs/etc/wpa_supplicant.conf`
  - `package/handheld-ui/src/main.c`

## 目标

- 识别 USB 无线网卡 8188ETV（`0bda:0179`）
- 使用内核 5.4.99 自带 staging `r8188eu` 驱动
- 支持 WPA/WPA2 连接
- 开机自动加载驱动、启动 `wpa_supplicant`、运行 `udhcpc`
- UI 状态栏和设置页显示真实 WiFi 状态

## 硬件与驱动

8188ETV 的 USB ID 为 `0bda:0179`。内核 5.4.99 的
`drivers/staging/rtl8188eu/os_dep/usb_intf.c` 已包含：

```c
{USB_DEVICE(USB_VENDER_ID_REALTEK, 0x0179)}, /* 8188ETV */
```

因此不引入外部 `lwfinger/rtl8188eu` 驱动，避免与内核模块重名。

## USB Host

F1C100s 只有一个 USB0。USB0 的 OTG ID 是 PE2，板子上 PE2 同时接
Type-C CC 节点：`R20 51K` 上拉到 3.3V，`R21 0R` 短接 CC1/CC2。
插上 sink（OTG 转接头、U 盘、WiFi 网卡）后 CC 被拉低，PE2=0；
没插设备时 PE2=1。

设备树使用：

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

`dr_mode = "host"` 让 MUSB 的 `port_mode = MUSB_HOST`，根 hub 上电时
`musb_has_gadget()` 返回 true，`musb_start()` 才会执行，控制器进入
`a_wait_bcon`。`usb0_id_det-gpios` 仍然保留，用来把 PE2 配成
`gpio_in`，让 PHY 看到正确的 ID 电平。

不要用 `dr_mode = "otg"`：在没有 gadget driver 的情况下，
`musb_has_gadget()` 返回 false，`musb_start()` 不会被调用，MUSB 会
停在 `b_idle`，即使 extcon 已经是 Host 也不会枚举。保留内核现有
`CONFIG_USB_MUSB_DUAL_ROLE=y`。

## 内核

`linux.defconfig` 增加：

```text
CONFIG_R8188EU=m
```

生成：

```text
/lib/modules/5.4.99/kernel/drivers/staging/rtl8188eu/r8188eu.ko
```

模块别名包含：

```text
usb:v0BDAp0179d*... r8188eu
```

## 固件与用户空间

`liulianpi_defconfig` 增加：

```text
BR2_PACKAGE_LINUX_FIRMWARE=y
BR2_PACKAGE_LINUX_FIRMWARE_RTL_81XX=y
BR2_PACKAGE_WPA_SUPPLICANT=y
BR2_PACKAGE_WPA_SUPPLICANT_CLI=y
BR2_PACKAGE_WPA_SUPPLICANT_PASSPHRASE=y
BR2_PACKAGE_WPA_SUPPLICANT_DEBUG_SYSLOG=y
BR2_PACKAGE_IW=y
BR2_PACKAGE_WIRELESS_REGDB=y
```

安装：

```text
/lib/firmware/rtlwifi/rtl8188eufw.bin
/usr/sbin/wpa_supplicant
/usr/sbin/wpa_cli
/usr/sbin/wpa_passphrase
/usr/sbin/iw
```

## 启动脚本

新增 `S98wifi`，位于 `S99ui` 之前：

1. `modprobe r8188eu`
2. 等待 `wlan0`
3. `ifconfig wlan0 up`
4. 如果 `/etc/wpa_supplicant.conf` 没有 `network={}`，只加载驱动并退出
5. 有配置时启动 `wpa_supplicant -D nl80211`
6. `udhcpc -i wlan0 -b`

停止时终止 `wpa_supplicant`、`udhcpc` 并 down 接口。

## 串口配置

`wifi-connect`：

```sh
wifi-connect "SSID" "password"
```

开放网络：

```sh
wifi-connect "SSID"
```

脚本使用 `wpa_passphrase` 生成 `/etc/wpa_supplicant.conf`，然后重启
`S98wifi`。真实密码不写入仓库，仓库只提供空模板。

状态检查：

```sh
wifi-status
```

输出示例：

```text
state=up carrier=1 ssid=MyAP signal=-65 dBm ip=192.168.1.23
```

## UI 状态

`main.c` 增加：

- `wifi_iface_present()`
- `wifi_link_up()`
- `wifi_status_text()`

行为：

- 状态栏 WiFi 图标在 `carrier=1` 时用主色高亮
- 设置页 WiFi 行每 3 秒刷新：
  - `未检测到`
  - `未连接`
  - `SSID · -65 dBm`
  - `SSID · 等待 IP`
- 状态栏只读 `/sys/class/net/wlan0/carrier`，不每秒 popen
- 设置页使用 `iw dev wlan0 link` 和 `getifaddrs()` 获取 SSID/信号/IP

## 构建验证

```text
r8188eu.ko                          458K
rtl8188eufw.bin                      14K
wpa_supplicant                      769K
wpa_cli                              66K
iw                                  166K
rootfs.squashfs                 5,271,552 B
7MiB 余量                        2,068,480 B
```

设备树验证：

```text
usb@1c13000:
    status = "okay";
    dr_mode = "host";
```

## 实机验证待做

烧录后执行：

```sh
dmesg | grep -iE "usb|r8188eu|8188"
lsusb
ip link
iw dev
```

预期：

```text
0bda:0179 Realtek 802.11n NIC
r8188eu 1-1:1.0 wlan0: renamed from wlan0
```

连接：

```sh
wifi-connect "SSID" "password"
iw dev wlan0 link
udhcpc -i wlan0
ping -c 3 192.168.1.1
```

## 已知风险

- 板子 USB VBUS 供电不足时，`lsusb` 不会出现设备
- 如果 MUSB host 枚举异常，下一步切
  `CONFIG_USB_MUSB_HOST=y` 并关闭 dual-role
- staging `r8188eu` 稳定性需要在实机验证
- 当前只验证 WPA/WPA2 PSK；WPA3/Enterprise 未启用
- rootfs 余量从约 3.1MB 降到约 2.0MB，后续新增包需注意 7MiB 限制

## 回滚

1. DTS 改回 `dr_mode = "peripheral"`
2. 移除 `CONFIG_R8188EU=m`
3. 移除 WiFi 相关 Buildroot 包
4. 删除 `S98wifi`、`wifi-connect`、`wifi-status`
5. UI 的 WiFi 状态改动可单独保留
