# 变更记录 2026-12-13：首页图标长按拖动排序

- 日期：2026-12-13
- 主题：首页应用图标支持长按拖动重排，跨页移动并持久化
- 关联包：`package/handheld-ui`

## 原因

首页应用顺序由 `apps/registry.inc` 固定，用户无法调整。需要在首页支持
类似手机桌面的长按拖动排序，并且重启后保留顺序。

## 交互

- 短按 item：打开应用
- 长按约 400ms：图标放大到约 1.06 倍、阴影增强并上浮
- 拖动时：
  - 图标和名称作为整体跟随手指
  - 原位置淡出
  - 其他图标实时让位，移动动画 150ms ease-out
  - 目标槽位直接空出完整 150×180 应用区域，无边框、无占位块
  - `tileview` 横向滚动暂停
- 拖到屏幕左/右边缘并停留约 500ms：页面平滑滑动切换第 1/2 页
- 第一次跨页后锁定页面，本次拖动内不再切页
- 松手：拖动图标吸附到目标槽位并缩回 1.0，动画 160ms
- 排序完成后写入配置，不整页重建
- 页码点宽度过渡 120ms
- 拖动结束抑制一次点击和按键音，避免误启动应用

## 实现

### 首页 item

`shell_home.c` 把原来的图标和标签改为 150×180 item 容器：

```text
item
  ├── 阴影
  ├── 150×150 图标
  └── 应用名称
```

短按、长按、拖动都作用在同一个容器上。

### 拖动层

- 长按后创建全屏透明拖动层
- 拖动代理带阴影，放在 `tileview` 上方
- 拖动代理中的图标使用 `lv_image_set_scale()` 从 1.0 放大到 1.06
- 其他 item 按 `preview_order[]` 实时移动，不删除重建
- 目标槽位不绘制边框、底色或遮罩，直接留出完整应用区域
- 拖动时关闭 `tileview` 横向滚动
- 边缘切页使用 `LV_ANIM_ON` 页面滑动
- 第一次跨页后设置 `page_locked`，忽略后续边缘切页
- 通过 `LV_EVENT_SCROLL_END` 等页面滑完后再重排目标页
- 页面滑完后强制停止滚动、对齐目标页并重新关闭横向滚动
- 松手后代理吸附到目标槽位，同时缩回 1.0
- 落位完成后只同步 item 位置和顺序，不重建首页

### 顺序存储

`app_registry.c` 增加运行时顺序：

- `app_order_init(csv)`
- `app_order_move(from, to)`
- `app_order_to_csv(buf, size)`
- `app_at()` 返回当前顺序

配置新增：

```text
app_order=settings,files,clock,calculator,about,music,photos,video
```

解析规则：

- 未知 App ID 忽略
- 重复 ID 忽略
- 配置缺少的 App 按注册表顺序追加
- 新增 App 自动出现在末尾
- 旧配置没有 `app_order` 时使用注册表默认顺序

### 分页规则

- 第 1 页固定 6 个 App
- 第 2 页固定 2 个 App
- 跨页移动只改变哪些 App 属于哪一页，不改变分页数量
- 第 1 页拖入一个 App 时，原第 1 页最后一个 App 自动回到第 2 页
- 第 2 页同理

## 构建结果

- `handheld-ui` 8,779,684 B
- `mp4play` 132,728 B
- `rootfs.squashfs` 6,979,584 B
- 7MiB 余量 360,448 B

## 验证

- `test-app-order.c`：
  - 默认顺序
  - CSV 解析
  - 无效/重复 ID
  - 缺失 App 追加
  - 同页移动
  - 跨页移动
  - 序列化
- `test-sound-config.c`：
  - `app_order` 保存和加载
- 宿主触摸模拟：
  - 长按浮起和图标放大
  - 同页拖动时其他图标实时让位
  - 松手吸附和缩回动画
  - 拖到右边缘后页面平滑切到第 2 页
  - 跨页后继续左右拖动，页面保持不动
  - 跨页目标页实时留出完整空位
  - 跨页放置后顺序变化
  - 深色/浅色主题效果
  - `app_order` 写入配置
- `python3 package/handheld-ui/tests/run-ui.py`
- `python3 package/handheld-ui/tests/run-backend.py`
- `python3 package/handheld-ui/tools/check-app-layout.py`
- 完整镜像构建通过
- `rootfs.squashfs` 内 `busybox`、`preinit` 属主为 `root/root`
- `sysimage-nor.img` 各分区偏移魔数正常

## 实机确认

1. 短按图标仍正常打开应用
2. 长按约 0.5 秒进入拖动，图标和名称跟随手指
3. 同页拖动松手后顺序变化
4. 拖到左右边缘停留约 0.5 秒可切换页面
5. 跨页放置后两页 App 数量仍为 6 / 2
6. 拖动过程中不会误启动应用或播放按键音
7. 普通左右滑动仍能翻页
8. 重启 UI 后顺序保留
9. `/root/.handheld-ui.conf` 包含 `app_order=`

## 回滚

1. 删除 `app_order` 配置读取/保存
2. 恢复 `app_at()` 直接返回注册表顺序
3. 恢复 `shell_home.c` 的独立图标/标签创建和点击逻辑
4. 删除拖动层、长按和边缘切页逻辑
5. 重新构建 `handheld-ui`
