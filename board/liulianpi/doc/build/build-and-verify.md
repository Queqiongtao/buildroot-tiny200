# 构建、校验与烧录

## 宿主环境要求

- Linux(x86_64),已安装 Buildroot 所需依赖(见仓库根 `README.md`)。
- **宿主 glibc ≥ 2.33 时注意 fakeroot 兼容性**:本仓库使用的 fakeroot 1.20.2
  需要额外补丁才能在新 glibc 上正确伪造文件属主,否则 **所有 rootfs 镜像的属主都会
  变成构建用户(如 uid 1000)**,引发启动失败。详见
  `../troubleshooting/rootfs-uid1000-setuid-busybox.md`。
  构建完成后务必执行下面的“产物必查清单”确认属主为 root。

## 配置与构建

```shell
# 一次性应用板级 defconfig(会重置 buildroot 配置)
make liulianpi_defconfig

# 常规构建
make -j$(nproc)
```

修改板级配置后的增量重建方式:

| 改动 | 命令 |
| ---- | ---- |
| U-Boot defconfig(`uboot.defconfig`) | `make uboot-dirclean uboot` |
| U-Boot 补丁(`board/allwinner/suniv-f1c100s/patch/u-boot/`) | `make uboot-dirclean` 后执行 `make uboot` |
| 内核 DTS / 内核配置 | `make linux-rebuild`(DTS 在 build 阶段重新拷贝并编译) |
| **内核补丁**(`board/allwinner/suniv-f1c100s/patch/linux/`) | `make linux-dirclean linux`(补丁只在解包阶段应用,rebuild 不会重新打补丁) |
| rootfs 内容 / fakeroot / busybox | 删除镜像后 `make`:`rm -f output/images/rootfs.* output/images/sysimage-*.img && make` |

> rootfs 镜像文件被删除后才会重新生成;只改板级源文件不删镜像时,`make` 不会重建 rootfs。

对于 USB 热插拔已成功、预插冷启动仍失败的诊断版本，参见
[USB 预插冷启动枚举诊断](../changes/2026-12-05-usb-coldplug-diagnostics.md)。
该轮交付的 `output/usb-coldplug-diagnostics/kernel.itb` 可单独更新 `kernel` 分区。

## 构建产物(output/images)

| 文件 | 说明 |
| ---- | ---- |
| `u-boot-sunxi-with-spl.bin`      | SPL + U-Boot(烧在 0x0) |
| `splash.bmp`                     | 开机图(必须是 24bpp,见下) |
| `zImage` / `devicetree.dtb`      | 内核镜像与设备树 |
| `kernel.itb`                     | FIT 镜像(zImage + devicetree.dtb),由 post-image 脚本生成 |
| `rootfs.squashfs`                | 只读根文件系统(rom 分区) |
| `sysimage-nor.img`               | **NOR 整包镜像**(16MiB,实际烧写对象) |

`sysimage-nor.img` 布局自检:

```shell
for off in 0x0 0x80000 0x100000 0x600000 0xd00000; do
  printf "%s: " $off
  dd if=output/images/sysimage-nor.img bs=1 skip=$((off)) count=8 2>/dev/null | od -A n -t x1z
done
```

预期:

| 偏移 | 期望魔数/内容 |
| ---- | ------------- |
| 0x000000 | `16 00 00 ea 65 47 4f 4e`(`eGON.BT0`,sunxi SPL 头) |
| 0x080000 | `42 4d`(`BM`,BMP 文件头);`bit_count` 必须为 24(0x18) |
| 0x100000 | `d0 0d fe ed`(FDT/FIT 魔数) |
| 0x600000 | `68 73 71 73`(`hsqs`,squashfs 魔数) |
| 0xD00000 | 全 `ff`(overlay 分区擦除态,未烧过数据) |

## 产物必查清单(每次构建后)

```shell
# 1) 镜像内文件属主必须是 root/root
output/host/bin/unsquashfs -ll output/images/rootfs.squashfs | grep -E "bin/busybox|preinit"
#   期望:-rwsr-xr-x root/root ... bin/busybox
#         -rwxr-xr-x root/root ... preinit
tar tvf output/images/rootfs.tar | grep -E "\./bin/busybox"
#   期望:-rwsr-xr-x 0/0 ... ./bin/busybox

# 2) fakeroot 的 stat 拦截符号存在(glibc >= 2.33 宿主必需)
nm -D output/host/lib/libfakeroot.so | grep -E " T (lstat|stat|fstat|fstatat)$"
#   期望:4 个符号全部输出

# 3) U-Boot 开机图命令已编入
grep -c "There is no valid bmp file" output/images/u-boot-sunxi-with-spl.bin
#   期望:1

# 4) squashfs 大小必须 < 7MiB(rom 分区大小),否则会写穿 overlay
ls -l output/images/rootfs.squashfs

# 5) bootargs 含 console=tty0(FIT 内 DTB 与 devicetree.dtb 逐字节一致)
output/host/bin/linux-dtc -I dtb -O dts output/images/devicetree.dtb | grep bootargs

# 6) 内核补丁 0017 已应用(panel-simple 支持 "simple-panel")
grep -c 0017 output/build/linux-5.4.99/.applied_patches_list
grep -c '"simple-panel"' output/build/linux-5.4.99/drivers/gpu/drm/panel/panel-simple.c
#   期望:各为 1
```

烧录后运行时的显示/DRM 验收(目标机):

```sh
ls /sys/class/drm/                    # 应有 card0
cat /sys/class/graphics/fb0/name      # DRM 就绪后为 sun4i-drmdrmfb(启动早期为 simple)
dmesg | grep -iE "sun4i-drm|fb0"      # 有组件 bound 记录
fb-test -r                            # LCD 全屏红
```

## 音视频播放验证（cedrus / mp4play）

目标机检查：

```sh
ls /dev/video*                        # cedrus 应创建 /dev/video0
ls /dev/dri/                          # card0
dmesg | grep -i cedrus
```

### SD 卡与测试文件

系统会通过 udev 和 `S99sdcard` 自动把 `mmcblk0p1` 挂载到 `/mnt/sd`
（VFAT，读写，UTF-8 文件名）。插入后用 `mount | grep /mnt/sd` 确认；
也可以手动挂载：

```sh
mkdir -p /mnt/sd
mount -t vfat -o rw,noatime,iocharset=utf8 /dev/mmcblk0p1 /mnt/sd
```

注意：U-Boot 会先扫描 SD 卡；作为数据盘时不要在 SD 上放 `kernel.itb`，
否则可能优先从 SD 启动。

### mp4play（视频 + 音频）

```sh
modetest -M sun4i-drm                 # 查看 plane 序号
mp4play /mnt/sd/test.mp4              # 自动播放视频和 AAC 音频
mp4play -m /mnt/sd/test.mp4           # 静音，只显示视频
mp4play -l /mnt/sd/test.mp4           # 循环播放
mp4play -b 4 /mnt/sd/test.mp4         # 覆盖 capture buffer 数（4..9）
mp4play -p 1 /mnt/sd/test.mp4         # plane 0 不是视频层时指定 plane
mp4play -o /mnt/sd/test.mp4           # 带 OSD：暂停/seek/±10s/退出
```

首页“视频”应用会列出 `/mnt/sd` 下顶层的 MP4。点击后 UI 退出，supervisor
启动 `mp4play -o`；播放结束或 OSD“退出”后 UI 重启。OSD 是底部悬浮玻璃控制条：
`-10s`、播放/暂停、`+10s`、可拖动进度条、时间、关闭；图标来自
Material Symbols，时间是 MiSans 子集。音量改为左侧边缘上下滑动：OSD 隐藏时
左侧 1/4 屏幕可滑动，OSD 显示时只允许最左 60px；上滑增大、下滑减小，
底部左侧显示竖向音量条和数值 1.5 秒。播放器内部换算为 Codec 的 0..63 后设置
ALSA，并把百分比写入 `/var/run/handheld-volume-pct`；UI 重启后读取并保存，
设置页和主页会显示新音量。OSD 使用两块 ARGB8888 dumb buffer 轮换，
只画后台 buffer 再切换 plane，点击/拖动时不会写入正在扫描的 framebuffer。
OSD 按钮按手指操作放大：播放键直径 64px，其余按钮 56px，触摸热区约
76..84px；热区重叠时选择距离手指最近的按钮。
OSD 依赖 DRM overlay plane，实机可用 `modetest -M sun4i-drm` 检查。

播放中在屏幕左侧上下滑动，音量应连续变化，底部左侧显示 1.5 秒音量条和数值。
OSD 隐藏时左侧 1/4 可滑动；OSD 显示时只测试最左 60px，避免误触返回按钮。
0 和 100 应正确夹紧；串口同时打印：

```text
audio: user volume 60/100
```

退出播放器后进入设置页，音量滑杆应保持在 60。

seek 时播放器会保留当前正在显示的一帧，串口可见：

```text
display: hold fb 60 across seek
display: released seek-hold fb 60
```

第一行表示旧帧已保留，第二行表示新目标帧已显示并释放旧 FB；这期间不应
出现视频层黑屏。

seek 保留旧帧时，新解码段可能只能拿到 8/9 个 capture buffer，串口会打印：

```text
display: hold fb 60 across seek
vdec: created only 8/9 buffers for type 1
vdec: capture buffers 8/9, continuing
vdec: using 8/9 capture buffers (seek hold)
```

这是预期的 CMA 复用行为，不应出现 `video: playback error`，也不应退出播放器。

暂停状态下拖动进度条或按 `±10 秒`，画面应跳到目标帧并继续保持暂停：

- OSD 仍显示暂停图标
- 不从目标位置重新播放音频
- 串口打印 `paused seek: ... displayed frames`
- 按播放后从最后 seek 的位置继续
- 连续多次暂停 seek 不应黑屏或退出

播放器的 stdout/stderr 只写串口 `/dev/ttyS0`；session handoff 期间 UI 不重新
绑定 fbcon，并在进入/退出时清空 `/dev/fb0`，因此 LCD 上不会再出现
`Console: switching...`、`handheld-ui: exiting` 或旧 boot console 文本。
session 结束后 supervisor 立即重启 UI，不再额外等待 1 秒。

OSD 图标和数字字形由脚本生成；修改字体或图标后重新生成：

```sh
python3 package/vdec-selftest/tools/gen-osd-assets.py
output/host/bin/host-make vdec-selftest-dirclean vdec-selftest
```

显示模式：

```sh
mp4play -V /mnt/sd/test.mp4           # 默认：按显示尺寸建 FB，裁掉编码 padding
mp4play -C /mnt/sd/test.mp4           # 回退：coded FB，整体缩小留黑边
mp4play -F /mnt/sd/test.mp4           # 回退：coded FB，铺满并让 DEFE 裁剪
```

如果 fbcon 控制台盖住了视频层，可临时解绑：

```sh
echo 0 > /sys/class/vtconsole/vtcon1/bind
```

### 音频自检

```sh
audio-test                            # 播放 /usr/share/audio/test-tone.wav
audio-test /mnt/sd/test.wav           # 播放指定 WAV
```

### 支持范围与限制

- 视频：H.264 Constrained Baseline，yuv420p，单 slice/帧，恒定帧率
- 音频：AAC-LC 48kHz 立体声；其他音频格式不会播放
- 实时上限 720p；1024×600 为日常格式，文件和解码负载最小
- 1080p 可以解码，但约 11~18fps，A/V 会逐渐不同步，不作为支持格式
- HEVC/VP9/AV1 需要先在主机用 `tools/convert-for-f1c100s.sh` 转码

`vdec_selftest` 仍然保留，用于只验证视频链路：

```sh
vdec_selftest /mnt/sd/test.mp4
vdec_selftest -p 1 /mnt/sd/test.mp4
```

详细限制和转码参数见：

- `../changes/2026-11-04-cedrus-video-bringup.md`
- `../changes/2026-11-10-mp4play-aac-audio.md`
- `../changes/2026-11-14-mp4play-1080p-720p-test.md`
- `../changes/2026-11-14-mp4play-original-size-geometry.md`
- `../changes/2026-11-14-sdcard-auto-mount.md`

### 共享板级改动说明

cedrus/DEFE 内核补丁和 `linux.defconfig` 位于共享目录
`board/allwinner/suniv-f1c100s/`，sipeed/widora/hatlab 等 suniv 板也会编入；
其他板的设备树仍使用 staging cedar 驱动，不会切换到 cedrus。当前仅在
LiuLianPi 上完成实测。

## 触摸验证（GT911）

GT911 接在 I2C0 的 PE11/PE12，INT=PE3，RST=PE9，I2C 地址 0x5d。
驱动使用内核自带的 `goodix`，已编入内核（不是模块）。

```sh
dmesg | grep -iE "goodix|gt911|i2c"

i2cdetect -y 0
# 0x5d 显示 UU 表示 goodix 驱动已绑定；显示 -- 表示芯片没有响应

cat /proc/bus/input/devices
# 应看到 "Goodix Capacitive TouchScreen" 和 ABS_MT_POSITION_X/Y

evtest /dev/input/eventX
# 触摸时观察 ABS_MT_SLOT / ABS_MT_POSITION_X/Y

export TSLIB_TSDEVICE=/dev/input/eventX
ts_test_mt
# tslib 多点触摸画线测试
```

如果 X/Y 方向不对，在 `devicetree.dts` 的 `touchscreen@5d` 里加：

```dts
touchscreen-swapped-x-y;    /* X/Y 交换 */
touchscreen-inverted-x;     /* X 反向 */
touchscreen-inverted-y;     /* Y 反向 */
```

0x5d 没有响应时，把 `reg` 改成 `<0x14>` 再试。详细接线和构建说明见
`../changes/2026-12-02-gt911-touch.md`。

## 掌上 UI 验证

镜像默认由 `S99ui` 自动启动 `handheld-ui`（LVGL 9.6.0，HyperOS 4 柔光玻璃风格，DRM/KMS，失败回退 fbdev，evdev 触摸）。
应用架构、启动链、UI 流程和资源生成说明见
[handheld-ui 应用技术文档](../../../../package/handheld-ui/doc/README.md)。

串口调试命令：

```sh
ps | grep handheld-ui
ls -l /dev/dri/card0 /dev/input/event0
dmesg | grep -iE "sun4i-drm|atomic|fb0"
mount -t debugfs none /sys/kernel/debug 2>/dev/null
cat /sys/kernel/debug/dri/0/clients   # handheld-ui 的 master 应为 y
/etc/init.d/S99ui stop      # 停止 UI，回到串口控制台
/etc/init.d/S99ui start     # 重新启动 UI
```

预期：

- 开机直接进入 HyperOS 4 风格主界面：状态栏、150px 2.5D 图标、
  3×2 横向分页网格、运行时页码点和短手势条
- 首页状态栏下方没有时钟、日期、SD、USB 或音量块，应用区上移居中
- 短按首页图标打开应用；长按约 0.5 秒后图标放大、上浮并跟随手指
- 拖动时其他图标实时让位；松手后图标吸附到目标槽位并缩回
- 拖到同页其他槽位松手后顺序变化；拖到左右边缘停留约 0.5 秒可平滑切页
- 第一次跨页后本次拖动锁定页面，继续左右拖动时整页不再移动
- 拖动过程中不会误启动应用或播放按键音；普通左右滑动仍可翻页
- 重启 UI 后首页顺序保留，`/root/.handheld-ui.conf` 包含 `app_order=`
- 在图标区左右滑动可切换第 1/2 页，状态栏固定不动；
  页码点跟随当前页变化；底部无 Dock 图标
- 状态栏显示时间与 SD/WiFi/USB/电池图标；SD 挂载时高亮
- 默认启动串口不再每秒输出 `sysmon:`；设置 → 系统 → 调试日志可打开
  “调试日志总开关”和“LVGL 调试日志”
- 点击图标或名称进入应用，返回按钮回桌面
- 设置页为玻璃分组列表：深色模式 switch 切换后立即生效，音量滑杆可用
- 设置页没有“退出界面”入口；停止 UI 使用串口 `/etc/init.d/S99ui stop`
- 文件页支持 SD 卡内逐级目录浏览：路径栏、刷新、返回上一级、SD 容量卡片；
  每个条目显示文件夹/视频/图片/音频/文档/文件类型和文件大小
- 从设置进入“关于”，返回应回到设置而不是桌面
- 时钟每秒更新，底部显示世界时钟/闹钟卡片；计算器数字/运算符分色
- `kill -9 $(pidof handheld-ui)` 后 supervisor 自动重启，串口会打印
  `ui-supervisor: handheld-ui exited rc=...`
- 串口没有 `[Error] drmSetMaster failed` 或
  `[Error] drmModeAtomicCommit failed`
- 打开调试日志后，串口每秒输出 sysmon 性能行：

  ```text
  sysmon: 32 FPS (refr_cnt: ... | redraw_cnt: ...), refr 31ms (render 24ms | flush 7ms), CPU ...%
  ```

  `render` 是软件绘制时间，`flush` 是等待 DRM 翻页/vblank 的时间。
  转场时重点看这两个值，判断瓶颈在 CPU 绘制还是显示提交。

如果 UI 被内核日志覆盖，可手动解绑：

```sh
echo 0 > /sys/class/vtconsole/vtcon1/bind
```

如果异常退出后 LCD 控制台没有恢复：

```sh
echo 1 > /sys/class/vtconsole/vtcon1/bind
```

详细说明见 `../changes/2026-12-02-handheld-ui.md`。

## WiFi 验证（RTL8188ETV）

USB 设备不枚举时，参照
[USB Host 交接清理与硬件状态诊断](../changes/2026-12-05-usb-host-handoff.md)。
`a_wait_bcon` 是软件等待状态，须结合 `DEVCTL` 与实际枚举结果判断。

```sh
lsusb
dmesg | grep -iE "usb|r8188eu|8188"
ip link
iw dev
wifi-status
```

预期：

```text
0bda:0179 Realtek 802.11n NIC
r8188eu 1-1:1.0 wlan0: renamed from wlan0
```

配置并连接：

```sh
wifi-connect "SSID" "password"
iw dev wlan0 link
udhcpc -i wlan0
ping -c 3 192.168.1.1
```

UI 预期：

- 状态栏 WiFi 图标在连接后高亮
- 设置页 WiFi 行显示 `SSID · -65 dBm`
- 不配置网络时显示 `未连接`，但 `wlan0` 仍应存在

如果 `lsusb` 没有设备，先检查 USB Host 模式和板子 VBUS 供电。
如果 `wlan0` 不存在：

```sh
modprobe r8188eu
dmesg | tail -40
```

## 烧录

### 方法一:FEL 全量烧写(推荐,NOR 无需可用 bootloader)

```shell
./flashutils/linux/fel-nor-all.sh
```

详细说明见 `flashutils/README.md` / `flashutils/README.zh.md`。

### 方法二:U-Boot DFU 窗口

上电后 U-Boot 会停留 3 秒(`DFU waiting on SPI-NOR...`),可用 `dfu-util`
更新各分区;分区别名定义在 `board/allwinner/generic/uboot.env` 的 `nor_dfu_info`。

## 已知构建环境坑

1. **`output/host/bin` 中手工放置的无 RPATH 二进制会打断构建**
   (例如手工放入的 `sunxi-fel`)。Buildroot 在任意 host 包安装后会执行
   `support/scripts/check-host-rpath`,扫描 `output/host/bin`、`sbin`,发现
   依赖 `output/host/lib` 中库却没有 RPATH 的 ELF 就报错:
   `ERROR: package ... installs executables without proper RPATH`。
   处理:临时移走该二进制,或为其补 RPATH:
   `patchelf --set-rpath '$ORIGIN/../lib' output/host/bin/sunxi-fel`。
   注意 `flashutils/linux/fel-nor-all.sh` 使用的是自带的
   `flashutils/linux/bin/sunxi-fel`,不依赖 `output/host/bin`。

2. **开机图必须为 24bpp BMP**。U-Boot legacy video 路径
   (`drivers/video/cfb_console.c` 的 `video_display_bitmap`)只支持
   4/8/24bpp;32bpp 会打印 `Error: 32 bit/pixel bitmaps not supported`。
   当前 `board/allwinner/generic/splash.bmp` 已转换为 24bpp(像素与原始一致)。
   转换脚本思路见变更记录。

3. **宿主 GCC 15 下 host-gawk / host-gmp / host-mpfr / host-mpc / host-dtc 的兼容性**
   - `host-gawk 5.0.1` 在 GCC 15 默认的 gnu23 模式下，`()` 表示无参数，
     旧代码 `ssize_t (*readfunc)()` 会与 `read_one_line(int, void *, size_t)`
     类型冲突。仓库已加
     `package/gawk/0002-fix-readfunc-prototype.patch`，并在
     `package/gawk/gawk.mk` 的 host 构建参数中加 `-std=gnu17`。
   - `host-gmp 6.1.2`、`host-mpfr 4.0.2`、`host-mpc 1.1.0` 的 configure
     探测同样依赖旧式空参数列表；对应 `.mk` 已为 host 构建加 `-std=gnu17`。
   - `host-dtc 1.6.0` 的 `libfdt/fdt_overlay.c`、`fdtput.c` 在
     `-Werror` 下触发 `discarded-qualifiers`。仓库已在
     `package/dtc/dtc.mk` 的 host 构建参数中加
     `-Wno-error=discarded-qualifiers`。
   - `host-fakeroot 1.20.2` 在 glibc 2.43 下遇到 FTS 的
     `struct stat` / `struct stat64` 指针类型不匹配，以及 configure 探测
     中 `puts()` 隐式声明被 GCC 15 当成错误。仓库已加
     `package/fakeroot/0008-libfakeroot-cast-fts-statp-to-stat64.patch`，
     并在 host 构建参数中加
     `-std=gnu17 -Wno-error=implicit-function-declaration`。
   - `host-util-linux 2.35.1` 在 glibc 2.43 下会因缺少
     `<sys/pidfd.h>` 及 `libfdisk` 的类型转换告警被 GCC 15 拒绝；对应
     host 构建参数已加 `-Wno-error=implicit-function-declaration`、
     `-Wno-error=incompatible-pointer-types`、
     `-Wno-error=discarded-qualifiers`。
   - `host-e2fsprogs 1.45.6` 的 `typedef int bool` 与 GCC 15 的 gnu23
     冲突；同时宿主的 `uutils coreutils mkdir` 不被旧 configure 识别，
     会生成相对路径 `config/install-sh`。对应 host 构建已固定
     `-std=gnu17` 和 `ac_cv_path_mkdir=/usr/bin/mkdir`。
   - `host-python 2.7.18` 的 `typedef enum {false, true} bool` 同样与
     GCC 15 的 gnu23 冲突；host 构建已固定 `-std=gnu17`。
   - `host-gdb 8.2.1` 内置的 readline 在 GCC 15 下有 `wcwidth` 隐式声明、
     旧式函数指针和信号处理函数签名告警；host 构建已加
     `-std=gnu17 -D_GNU_SOURCE` 及对应的 `-Wno-error=` 选项。
   - U-Boot 2020.07 的 `pylibfdt` 与 SWIG ≥4.3 不兼容；已加
     `board/allwinner/suniv-f1c100s/patch/u-boot/0002-pylibfdt-swig-4.3-appendoutput-compat.patch`。
   - `host-squashfs 4.4` 的旧式 signal handler 在 GCC 15 下触发
     `incompatible-pointer-types`；host 构建参数已加
     `-std=gnu17 -Wno-error=incompatible-pointer-types`。
   这些只在较新的宿主工具链上出现，不影响目标板运行。

4. **宿主 GNU Make 4.4 + glibc 2.30 的重新执行循环**
   - 现象：`glibc ... Building` 长时间无输出，`/proc/<pid>/environ`
     中 `MAKE_RESTARTS` 持续增大。
   - 原因：宿主 `make 4.4.x` 与 glibc 2.30 的 makefile 重新生成逻辑不兼容。
   - 处理：

     ```shell
     make host-make
     output/host/bin/host-make -j$(nproc)
     ```

     `host-make` 是 Buildroot 构建的 GNU Make 4.2.1，不会触发该循环。
