# 变更记录 2026-12-04：调试日志总开关

- 日期：2026-12-04
- 主题：增加调试日志管理页，默认关闭 LVGL sysmon 刷屏
- 相关改动：
  - `package/handheld-ui/src/main.c`
  - `package/handheld-ui/src/font_mi_16.c`
  - `package/handheld-ui/src/font_mi_18.c`
  - `package/handheld-ui/src/font_mi_24.c`
  - `package/handheld-ui/doc/03-ui-flow.md`
  - `package/handheld-ui/doc/06-config-and-storage.md`
  - `package/handheld-ui/doc/09-known-issues.md`

## 问题

LVGL perf monitor 使用：

```c
#define LV_USE_PERF_MONITOR 1
#define LV_USE_PERF_MONITOR_LOG_MODE 1
#define LV_SYSMON_REFR_PERIOD_DEF 1000
```

每秒向串口输出：

```text
sysmon: 27 FPS ... CPU 4%
```

影响查看其他启动/驱动日志。

## 设计

设置 → 系统 → **调试日志**。

页面：

```text
调试日志
├── 调试日志总开关
└── 调试分类
    └── LVGL 调试日志
        FPS / CPU / render / flush
```

默认：

```text
log_master=0
log_lvgl=1
```

- 总开关默认关闭，开机不刷 sysmon
- 分类开关默认开启，打开总开关后立即恢复
- 总开关关闭时，分类开关只保存状态，不产生日志
- 分类表驱动，后续新增日志分类会自动出现在页面

## 配置

`/root/.handheld-ui.conf` 增加：

```text
log_master=0
log_lvgl=1
```

老配置文件没有这些字段时按默认值处理。`config_save()` 会写回。

## 运行时

### sysmon

```c
if (debug_log_master && debug_log_lvgl)
    lv_sysmon_performance_resume(disp);
else
    lv_sysmon_performance_pause(disp);
```

`main()` 在 display 创建后、主循环前应用一次；页面开关变化时再次应用。

### LVGL 日志

注册自定义打印回调：

```c
lv_log_register_print_cb(handheld_lv_log_cb);
```

行为：

- `LV_LOG_LEVEL_USER`：受总开关 + LVGL 分类控制
- `WARN` / `ERROR`：始终输出，避免完全看不到异常

`LV_USE_PERF_MONITOR_LOG_MODE` 保持不变，打开调试日志时仍输出到串口。

## 扩展方式

新增分类：

1. 增加一个 `bool debug_log_xxx`
2. 在 `debug_log_cats[]` 增加 `{ "xxx", "显示名", "说明", &debug_log_xxx }`
3. 配置读写增加 `log_xxx`
4. 使用处判断 `debug_log_master && debug_log_xxx`
5. 页面自动生成开关行

## 验证

- 默认启动：串口不再每秒出现 `sysmon:`
- 设置 → 系统 → 调试日志：总开关关闭，LVGL 调试日志开启
- 打开总开关：`sysmon:` 每秒恢复
- 关闭 LVGL 调试日志：`sysmon:` 停止
- 关闭总开关：所有调试分类停止
- 重启后配置保持
- `WARN/ERROR` 仍然输出
- host preview 页面布局正常

## 边界

该开关只控制调试日志：

- LVGL sysmon
- LVGL user 级调试输出
- 后续加入的调试分类

不控制：

- 内核 `printk`
- USB/DRM/驱动日志
- WiFi 服务日志
- supervisor 退出日志

## 构建产物

```text
handheld-ui       6,510,368 B
rootfs.squashfs   5,279,744 B
7MiB 余量          2,060,288 B
```

字体子集增加了“调试日志”等字符，体积略有变化，具体以最终构建为准。
