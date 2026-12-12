# 05 构建、烧录与调试

## 构建前提

- 已配置好 F1C100s Buildroot 工具链
- `BR2_PACKAGE_LVGL=y`
- `BR2_PACKAGE_HANDHELD_UI=y`
- 已安装 `tinyalsa`、`libdrm`
- 输出目录为默认 `output/`

`handheld-ui` 是本地 package：

```make
HANDHELD_UI_SITE = $(TOPDIR)/package/handheld-ui/src
HANDHELD_UI_SITE_METHOD = local
```

## 单独构建 UI

```sh
make handheld-ui
```

修改了资源 C 文件、字体、`main.c` 或 `apps/` 下的应用模块后，如果增量构建没有重新编译，使用：

```sh
make handheld-ui-dirclean
make handheld-ui
```

在本仓库的开发环境中，也可以使用：

```sh
output/host/bin/host-make handheld-ui-dirclean
output/host/bin/host-make handheld-ui -j$(nproc)
```

## 构建完整镜像

```sh
make
```

主要输出：

```text
output/target/usr/bin/handheld-ui
output/images/rootfs.squashfs
output/images/sysimage-nand.img
```

当前参考尺寸：

```text
handheld-ui       约 6.5 MB（stripped target）
rootfs.squashfs   约 5.28 MB
7MiB 限制余量      约 2.0 MB
```

具体数值以实际构建为准。rootfs 超过 7MiB 时，需要先裁剪字体、图标或壁纸。

## 烧录

FEL 全量烧写：

```sh
./flashutils/linux/fel-nor-all.sh
```

烧录前确认 `output/images/sysimage-nand.img` 是本次构建产物。

## 启动与停止

```sh
/etc/init.d/S99ui start
/etc/init.d/S99ui stop
/etc/init.d/S99ui restart
```

- `start`：启动 `ui-supervisor`
- `stop`：停止 supervisor，supervisor 会结束 `handheld-ui`
- UI 异常退出后 supervisor 会自动重启
- 界面内没有退出入口

## 串口调试

### 进程与设备

```sh
ps | grep -E "handheld-ui|ui-supervisor"
ls -l /dev/dri/card0 /dev/input/event0 /dev/fb0
cat /var/run/handheld-ui.pid
```

### 显示

```sh
dmesg | grep -iE "sun4i-drm|atomic|fb0"
mount -t debugfs none /sys/kernel/debug 2>/dev/null
cat /sys/kernel/debug/dri/0/clients
```

`handheld-ui` 作为 DRM master 时，`clients` 中对应行应为 `y`。

### 日志

```sh
logread | grep -i handheld
```

supervisor 会把退出原因写到 `/dev/console`：

```text
ui-supervisor: handheld-ui exited rc=0
ui-supervisor: too many failures, stopping
```

### WiFi

```sh
lsusb
dmesg | grep -iE "usb|r8188eu|8188"
lsmod | grep r8188eu
ip link
iw dev
wifi-status
```

如果 `lsusb` 没有设备：

- 检查 USB Host 模式是否生效
- 检查板子 USB VBUS 供电
- 检查 DTB 的 `usb_otg` 是否为 `dr_mode = "host"`，且 `usbphy` 是否包含
  `usb0_id_det-gpios = <&pio 4 2 GPIO_ACTIVE_HIGH>`（PE2）
- 检查 `dmesg` 是否出现 `Couldn't request ID GPIO`；如果只是 pinctrl
  初始化前的 defer、之后 PHY 已绑定，可以忽略

如果 `wlan0` 不存在：

```sh
modprobe r8188eu
dmesg | tail -40
```

连接：

```sh
wifi-connect "SSID" "password"
iw dev wlan0 link
udhcpc -i wlan0
ping -c 3 192.168.1.1
```

### 性能

串口每秒输出 sysmon 行：

```text
sysmon: 32 FPS (refr_cnt: ... | redraw_cnt: ...), refr 31ms (render 24ms | flush 7ms), CPU ...%
```

- `render`：软件绘制时间
- `flush`：等待 DRM 翻页/vblank 的时间
- `FPS`：实际刷新帧率
- 首页分页滑动时重点看 `render` 是否接近 50ms（20fps 边界）
- 如果低于 20fps，优先考虑缩小图标、减少阴影层或降低壁纸开销

## 常见问题

### 屏幕黑屏，但串口有 UI 日志

检查：

```sh
ls -l /dev/dri/card0
cat /sys/class/vtconsole/vtcon*/name
dmesg | grep -i fb0
```

可能是 DRM master 被占用、fbcon 未解绑，或显示时序问题。UI 会尝试回退
`/dev/fb0`。

### 触摸无响应

```sh
ls -l /dev/input/event0
cat /proc/bus/input/devices
dmesg | grep -i gt911
```

UI 打开 evdev 失败时不会退出，只会打印错误，因此界面能显示但无法点击。

### UI 反复重启

查看：

```sh
ps | grep ui-supervisor
logread | grep -i handheld
```

常见原因：

- 段错误
- DRM 初始化失败且 fbdev 也不可用
- 配置/时间文件损坏
- rootfs 满或动态库缺失

连续失败 5 次后 supervisor 会停止，避免死循环。

### rootfs 超过 7MiB

检查：

```sh
ls -l output/images/rootfs.squashfs
```

优先排查：

- 是否误加了多套壁纸
- 是否保留了未使用的字体子集
- 是否同时存在 140/150/160 多套图标
- 是否引入了未压缩的调试资源

## 相关文档

- [构建、校验与烧录](../../../board/liulianpi/doc/build/build-and-verify.md)
- [02 启动与运行](02-boot-and-runtime.md)
- [04 资源与字体](04-assets-and-fonts.md)
- [09 已知问题](09-known-issues.md)
