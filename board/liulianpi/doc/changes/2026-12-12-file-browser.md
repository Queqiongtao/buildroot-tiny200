# 变更记录 2026-12-12：SD 卡文件浏览器

- 日期：2026-12-12
- 主题：把“文件”页从 SD 顶层静态列表改成可逐级浏览的目录浏览器
- 关联包：`package/handheld-ui`

## 目标

- 只浏览 `/mnt/sd`，不暴露系统目录
- 点击文件夹进入下一级；返回按钮在子目录返回上一级，在根目录返回首页
- 路径栏显示当前目录并支持刷新
- 每个条目清楚区分类别：文件夹、视频、图片、音频、文档、其他文件
- 不做搜索、分类过滤和文件打开
- 文件名/路径支持常见中文，不出现字体方框

## 实现

### 文件页

`src/apps/files/app_files.c` 重写：

- `files_page_t` 保存当前路径、screen、content
- `files_rebuild()` 清空并重建路径栏、容量卡片和列表
- 根目录显示 SD 容量卡片；子目录直接显示列表
- `lstat()` 读取条目，忽略 `.`、`..`、符号链接和特殊文件
- 文件夹优先，再按名称 `strcasecmp` 排序
- 每个目录最多读取 200 项
- 文件夹行显示蓝色文件夹图标、“文件夹”和右侧箭头
- 文件行按后缀显示：
  - 视频：播放图标、`视频 · MP4`
  - 图片：图片图标、`图片 · JPG`
  - 音频：音乐图标、`音频 · MP3`
  - 文档：文件图标、`文档 · PDF`
  - 其他：文件图标、`文件 · BIN`
- 文件大小显示在右侧（B/KB/MB）
- 未挂载、读取失败、空目录分别使用空状态
- 目录点击通过 `lv_async_call()` 延迟重建，避免在点击回调里删除事件目标

### 中文文件名

`FONT_ZH`（`ui_font_mi_18`）只是常用子集。文件页创建一份字体副本：

```c
files_font = ui_font_mi_18;
files_font.fallback = &ui_font_cjk_a;
```

`ui_font_cjk_a` 已 fallback 到 `ui_font_cjk_b`。文件名、路径和类型标签都使用
这份字体，常见中文目录/文件名可以正常显示。

### 返回按钮

`ui_common` 增加：

```c
lv_obj_t *ui_std_screen_with_back(const char *title, lv_obj_t **content_out,
                                  lv_event_cb_t back_cb, void *user_data);
```

- 原有 `ui_std_screen()` 保持默认 `ui_nav_back()` 行为
- 文件页传入自己的回调：
  - 当前不是根目录：去掉最后一级路径，重新读取
  - 当前是根目录：调用 `ui_nav_back()`

`ui_chip()` 改为返回创建出的 chip，便于给“刷新”按钮绑定回调。

## 验证

主机：

- `python3 package/handheld-ui/tools/check-app-layout.py`
- `python3 package/handheld-ui/tests/run-ui.py`
- `python3 package/handheld-ui/tests/run-backend.py`
- `sh -n` 检查 supervisor/session-run

另用临时 LVGL host harness 加载真实 `app_files.c` 和字体，验证：

- SD 根目录列表、容量卡片、中文目录名
- 点击 `DCIM` 后路径变为 `SD 卡 / DCIM`
- 子目录 `Camera` 正常显示
- 页面删除后无崩溃

构建结果：

- `handheld-ui` 8,861,596 B
- `mp4play` 132,728 B
- `rootfs.squashfs` 7,000,064 B
- 7MiB 余量 339,968 B

实机待验收：

- 多级目录进入/返回
- 中文文件名/目录名
- 空目录、SD 卡拔出/插入
- 长目录滚动
- 连续进入/返回不崩溃

## 已知限制

- 点击文件不打开/不预览；只支持文件夹导航
- 没有搜索和分类过滤；分类只体现在行内图标和副标题
- 单目录最多 200 项
- 回车/返回路径由字符串处理限制在 `/mnt/sd` 内
- 文件名支持常见 CJK 范围，生僻字仍可能缺字

## 回滚

1. 恢复 `src/apps/files/app_files.c`
2. 删除 `ui_std_screen_with_back()`，恢复 `ui_chip()` 为 `void`
3. 重新构建 `handheld-ui` 和完整镜像
