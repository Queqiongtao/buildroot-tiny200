# 变更记录 2026-12-03：移除界面内退出入口，supervisor 自愈

- 日期：2026-12-03
- 主题：修复设置页滑动误触“退出界面”导致 UI 消失
- 相关改动：
  - `package/handheld-ui/src/main.c`
  - `package/handheld-ui/src/rootfs/usr/bin/ui-supervisor`
  - `board/liulianpi/doc/images/handheld-ui-settings.png`
  - `board/liulianpi/doc/build/build-and-verify.md`
  - `board/liulianpi/doc/changes/2026-12-02-handheld-ui.md`

## 现象

在设置页底部上下滑动后，UI 消失，串口打印：

```text
Console: switching to colour frame buffer device 128x37
```

之后停在 framebuffer 控制台，UI 没有自动恢复。

## 根因

1. 设置页内容高度刚好等于可视区域，实际没有可滚动空间。
2. 底部最后一行是“退出界面”，可点击；内容不能滚动时，滑动松手会被
   当作点击。
3. 点击后 `exit_click_cb()` 设置 `quit = 1`，主循环退出，执行
   `fbcon_set_bind(1)`，于是打印控制台切换日志。
4. `ui-supervisor` 当时把正常退出（rc=0）当成“主动离开 UI”，直接退出，
   所以 UI 不再重启。

这是界面入口设计问题，不是 DRM/KMS 显示故障。

## 修复

- 删除设置页的“退出界面”行和 `exit_click_cb()`，界面内不再提供退出入口。
- 退出 UI 只保留串口命令：

  ```sh
  /etc/init.d/S99ui stop
  ```

- `ui-supervisor` 改为：除非自己收到 `TERM/INT`，否则 UI 无论以什么
  状态退出都自动重启；串口打印退出码，保留 5 次失败上限。
- UI 正常退出路径增加串口日志：

  ```text
  handheld-ui: exiting
  ```

- 更新设置页预览截图和相关文档。

## 验证

- 在设置页底部反复滑动，确认不再退出。
- `kill -9 $(pidof handheld-ui)` 后 supervisor 自动重启。
- `/etc/init.d/S99ui stop` 仍能正常停止 UI。
- 串口可看到 `ui-supervisor: handheld-ui exited rc=...`。

## 影响

- 界面内不再有退出按钮；需要停止 UI 时使用串口。
- 镜像大小不变：

  ```text
  handheld-ui       1013488 B
  rootfs.squashfs   3825664 B
  ```
