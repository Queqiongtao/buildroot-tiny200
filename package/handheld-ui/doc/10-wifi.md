# 设置页 WiFi

入口：设置 → WiFi。可扫描附近网络，点击 SSID，用触摸键盘输入密码并连接。
已存网络自动重连，可修改密码或忘记；关闭 WiFi 会保存关闭状态。
列表区分当前、已保存、开放和加密网络，并显示信号强度。连接弹窗提供密码显示/隐藏与
长度提示；触摸键盘按下时高亮，松开后保留约 150 ms。按钮及网络行有按下和焦点反馈，
深色和浅色主题均使用相应配色。

## 组成

| 文件 | 作用 |
| --- | --- |
| `src/apps/settings/wifi-view.inc` | LVGL 页面、密码框与键盘，只在主线程操作对象 |
| `src/wifi-manager.c` | 独立守护进程，唯一的网络配置写入者 |
| `src/wifi.c` / `wifi.h` | IPC、原子快照读取、SSID 原始字节与显示文本解析 |
| `src/wifi-cli.c` | 与 UI 共用 IPC 的串口入口 |
| `S98wifi` | 管理进程启停 |
| `wifi-dhcp` | DHCP 租约代次隔离与网络地址清理 |

管理进程使用独立的 libwpa_client 命令和事件连接。请求使用
`/var/run/wifi-manager.sock`（0600），状态保存在 `/var/run/wifi-state`（0600）。
UI 只进行非阻塞 datagram 发送和本地快照读取，没有 shell 扫描或控制请求等待。
命令可能在后台等待 supplicant 超时，不占用 LVGL 主线程。

```mermaid
stateDiagram-v2
    [*] --> 等待网卡
    等待网卡 --> 未连接: 网卡出现并启动 supplicant
    未连接 --> 连接中: 选择网络
    连接中 --> 获取IP: 认证完成
    获取IP --> 已连接: 本次 DHCP 代次获得 IPv4
    连接中 --> 失败: 明确 WRONG_KEY 事件或 30s 超时
    获取IP --> 失败: 30s 无有效租约
    已连接 --> 未连接: 断开
    已连接 --> 关闭: 关闭开关
    关闭 --> 等待网卡: 打开开关
```

扫描期限 15s，关联期限 30s，DHCP 期限 30s。只有匹配当前网络 ID 的
`CTRL-EVENT-SSID-TEMP-DISABLED ... reason=WRONG_KEY` 才归类为认证密码错误。
本地长度检查显示密码格式错误；普通超时单独显示。状态中的 IPv4 必须对应当前
DHCP 客户端代次。断开、切换、关闭时使旧 token 失效，终止旧客户端，并在锁内清理
地址/默认路由/DNS；过期回调不能恢复旧地址。
连接请求 cookie 防止旧网络的连接状态提前关闭新网络的密码框。
最近一次操作结果与当前链路状态分开保存，因此回连旧网络不会抹掉新密码失败原因。

## 配置事务

继续使用 `/etc/wpa_supplicant.conf`。启动时原子补充 `update_config=1` 并保留旧网络。
新网络/新密码以带 `id_str="wifi-pending"` 的临时 profile 验证；失败/取消删除临时
profile 并恢复其他网络。只有认证成功才替换同 SSID/加密方式的旧 profile，清除临时标记，
调整优先级并 SAVE_CONFIG。DHCP 失败不丢弃已认证的密码。保存失败独立显示，不能承诺
重启后仍有该配置。异常退出后遗留的临时 profile 会在重启管理进程时清除。

已保存的其他 profile 保持启用，最近成功选择的网络优先。`wifi-connect` 不再覆盖整个
文件，也不重启服务。所有写操作经过单一后台进程；不要同时用外部 `wpa_cli` 修改配置。
配置及临时文件 0600，启动 supplicant 时 umask 077。密码通过本地控制 socket 发送，
不会进入 UI shell、子进程 argv 或应用日志。supplicant 2.9 的 quoted PSK 按字面解析，
不对引号和反斜杠重复转义。SSID 以原始字节保存，SET_NETWORK 使用十六进制，显示时
解码 UTF-8；扫描以原始 SSID + 安全类型去重，同类多个 BSSID 选最强信号。

## 构建与测试

```sh
output/host/bin/host-make olddefconfig
output/host/bin/host-make wpa_supplicant-reconfigure
python3 package/handheld-ui/tests/run-backend.py
python3 package/handheld-ui/tests/run-ui.py
output/host/bin/host-make handheld-ui-rebuild
output/host/bin/host-make
```

`run-backend.py` 在临时目录使用 fake supplicant 运行真实状态机，启用 ASan/UBSan
（受限环境关闭 LeakSanitizer），覆盖迁移/权限、多网络、密码特殊字符、错误事件 ID、
认证失败/超时/取消、有效 DHCP 代次、租约丢失、忘记与保存失败。
`run-ui.py` 使用真实 LVGL 和生成字库做无显示器渲染测试，输出深浅主题 PNG，模拟触摸
验证键盘按下和松开后的高亮及定时清除，并覆盖密码显示/重试/取消、已存/开放网络、
返回时继续连接及页面删除后的 timer 生命周期。
`test-supplicant.py` 可使用主机 `none` driver 版本的真实 supplicant 2.9 验证特殊
SSID/密码 SAVE_CONFIG 和重启 round trip；该主机构建同时使用 `CONFIG_L2_PACKET=none`。
交叉编译及静态测试无法替代板上无线认证、DHCP、触摸与重启验收。

## 更新与验收

本功能更新 rootfs 的 `rom` 分区即可；保留当前 U-Boot、kernel 和 overlay。
交付文件和 SHA256、大小检查在 `output/wifi-ui/`。

主机执行：

```sh
dfu-util -a rom -D output/wifi-ui/rootfs.squashfs
```

板上 U-Boot DFU 入口仍为 `run nor_dfu_info`，然后 `dfu 0 sf 0:0`。

验收：预插网卡复位 → 设置/WiFi 自动出现列表 → 错误密码有提示 → 正确密码获取 IPv4 →
返回不取消连接 → 保存第二个网络 → 再次复位自动重连 → 忘记指定网络 → 关闭并重启仍关闭。
再验证扫描中的拔插、无 DHCP、网络切换、取消重试与深浅主题。
需要日志时使用 `wifi-status` 和 `/var/log/wifi-manager.log`，无需输出配置中的凭据。

回滚可刷 `output/wifi-ui-baseline/rootfs.squashfs` 到 `rom`。overlay 中保存的网络配置
仍保留；旧实现只读状态、关闭状态文件由新管理进程使用。
本版本仅支持可见开放/WPA/WPA2 个人网络；不包含 WEP、企业认证、仅 WPA3、隐藏网络新增、
中文输入法或门户认证判断。“已连接”表示无线关联及 IPv4 租约有效，不代表互联网探测成功。
