# 故障复盘：DRM atomic commit 返回 -EACCES（master 在错误的 fd 上）

- 日期：2026-12-02
- 现象：串口打印 `handheld-ui: 1024x600, drm, evdev /dev/input/event0`，
  但 LCD 停在最后的内核日志画面，不进入 UI；`handheld-ui` 进程仍存活，
  supervisor 不重启；串口可以继续登录。
- 根因：UI 预打开 `/dev/dri/card0` 并在该 fd 上调用 `drmSetMaster()`，
  LVGL 内部又打开了自己的 fd。DRM master 是 **per-fd** 的，LVGL 的 fd
  不是 master；而 `DRM_IOCTL_MODE_ATOMIC` 是 `DRM_MASTER` 专属 ioctl，
  首次 atomic commit 返回 `-EACCES`。同时 LVGL 日志默认关闭，且 commit
  失败路径没有清空 `drm_dev->req`，下一帧在 `drm_flush_wait()` 的
  `poll(-1)` 上永久阻塞。

## 1. 现象与首次定位

启动日志的关键片段：

```text
Console: switching to colour dummy device 80x30
handheld-ui: 1024x600, drm, evdev /dev/input/event0
```

之后没有任何输出：

- LCD 保持内核日志的最后画面，没有 UI
- `ps | grep handheld-ui` 能看到进程
- `kill -9` 后 supervisor 会自动重启，但重启后仍然停在日志画面
- 串口控制台正常工作

`dmesg` 里 sun4i-drm 一切正常：

```text
sun4i-drm soc:display-engine: bound 1e00000.display-frontend
sun4i-drm soc:display-engine: bound 1e60000.display-backend
sun4i-drm soc:display-engine: bound 1c0c000.lcd-controller
sun4i-drm soc:display-engine: fb0: sun4i-drmdrmfb frame buffer device
```

所以不是 panel、TCON 或 DRM 驱动没起来，而是 **用户态提交被拒绝**。

## 2. 根因链

1. `package/handheld-ui/src/main.c` 在调用 LVGL 之前先打开 card0，得到 fd A：

   ```c
   drm_master_fd = open("/dev/dri/card0", O_RDWR);
   drmSetMaster(drm_master_fd);
   ```

   日志里没有 `drmSetMaster` 失败信息，说明 **fd A 确实成为了 master**。

2. `lv_linux_drm_set_file()` 内部通过 `drm_open()` **再打开一次** card0，
   得到 fd B（`src/drivers/display/drm/lv_linux_drm.c`）。

3. DRM master 是 per-fd，不是 per-process：

   - `drivers/gpu/drm/drm_auth.c` 的 `drm_master_open()`：
     第一个 primary fd 会调用 `drm_new_set_master()` 并设置 `is_master = 1`；
     后续 fd 只引用同一个 master，`is_master` 保持 0。
   - `drm_is_current_master()` 要求 `fpriv->is_master` 为真。

   因此 fd B 不是 master。

4. 内核把 atomic ioctl 标记为 master 专属：

   ```c
   /* drivers/gpu/drm/drm_ioctl.c */
   DRM_IOCTL_DEF(DRM_IOCTL_MODE_ATOMIC, drm_mode_atomic_ioctl, DRM_MASTER),
   ```

   非 master 调用在 `drm_ioctl_permit()` 里直接返回 `-EACCES`。

5. 为什么 `lv_linux_drm_set_file()` 还是返回成功、日志还打印 `drm`？
   - `DRM_IOCTL_MODE_CREATE_DUMB`、`DRM_IOCTL_MODE_ADDFB`、属性查询都不要求
     master。
   - 只有真正提交画面的 `DRM_IOCTL_MODE_ATOMIC` 失败。第一次 commit 还带着
     `MODE_ID`/`ACTIVE` 的初始 modeset，所以屏幕完全不变。

6. 为什么进程卡死不重启？
   - `lv_conf.h` 当时是 `LV_USE_LOG 0`，驱动里的 `LV_LOG_ERROR` 被编译掉。
   - LVGL 9.6 的 `drm_dmabuf_set_plane()` 在 commit 失败时只
     `drmModeAtomicFree(req)`，没有把 `drm_dev->req` 置 NULL。
   - 下一帧 `draw_buf_flush()` → `wait_for_flushing()` →
     `drm_flush_wait()`：

     ```c
     while(drm_dev->req)
         poll(&pfd, 1, -1);
     ```

     `req` 永远非空，UI 线程永久阻塞；进程活着，supervisor 不会重启。

## 3. 修复

### 3.1 不要在 UI 里预打开 card0

`main.c` 删除 `drm_master_fd`、`open()`、`drmSetMaster()` 以及对应清理：

```c
disp = lv_linux_drm_create();
if (disp) {
    if (lv_linux_drm_set_file(disp, "/dev/dri/card0", -1) == LV_RESULT_OK) {
        backend = "drm";
    } else {
        lv_display_delete(disp);
        disp = NULL;
    }
}
```

LVGL 自己打开的 fd 是第一个 primary client，会自动成为 master。
`drmSetMaster(fd A)` 当时能成功，也正说明没有其他 master 占用。

### 3.2 LVGL 补丁

新增
`package/lvgl/0001-linux-drm-require-master-and-fix-flush.patch`：

- `drm_setup()` 打开 fd 后主动 `drmSetMaster()`，失败立即报错并让
  `main.c` 回退 fbdev，而不是等到 commit 才失败
- atomic commit 失败后把 `drm_dev->req` 置 NULL，避免 `poll(-1)` 死等
- flush 失败后把 `drm_dev->act_buf` 置 NULL，保证下一帧重新选择 buffer

### 3.3 打开错误日志

`package/lvgl/lv_conf.h`：

```c
#define LV_USE_LOG 1
#define LV_LOG_LEVEL LV_LOG_LEVEL_ERROR
#define LV_LOG_PRINTF 1
```

以后再出现类似问题，串口会直接打印：

```text
[Error] ... drmModeAtomicCommit failed: Permission denied (13)
```

## 4. 重建

新增或修改 LVGL 补丁后必须清理重编，因为 Buildroot 只在解压阶段应用补丁：

```sh
output/host/bin/host-make lvgl-dirclean
output/host/bin/host-make lvgl
output/host/bin/host-make handheld-ui-dirclean
output/host/bin/host-make handheld-ui
rm -f output/images/rootfs.* output/images/sysimage-*.img
output/host/bin/host-make -j$(nproc)
```

## 5. 验证

串口：

```text
handheld-ui: 1024x600, drm, evdev /dev/input/event0
```

不应出现：

```text
[Error] ... drmSetMaster failed
[Error] ... drmModeAtomicCommit failed
```

确认 master 在 UI 自己的 fd 上：

```sh
mount -t debugfs none /sys/kernel/debug 2>/dev/null
cat /sys/kernel/debug/dri/0/clients
# handheld-ui 行的 master 应为 y
```

功能验证：

- LCD 直接进入主界面，不再停在日志
- 应用切换滑屏正常
- `kill -9 $(pidof handheld-ui)` 后 supervisor 自动重启并恢复 UI
- `/etc/init.d/S99ui stop` 后 fbcon 恢复；`start` 后 UI 重新出现

## 6. 经验

- **DRM master 是 per-fd，不是 per-process。** 不要为了“拿权限”预打开
  card0；真正执行 atomic commit 的 fd 必须是 master。
- `CREATE_DUMB` / `ADDFB` 不需要 master，所以“DRM 初始化成功”的日志不能
  证明提交链路正常。
- 用户态 DRM 失败必须打开 `LV_LOG_LEVEL_ERROR`，否则错误会被静默吞掉。
- commit 失败路径必须清空待处理请求和活动 buffer，否则等待 vblank 的循环
  会把整个 UI 线程挂死。
