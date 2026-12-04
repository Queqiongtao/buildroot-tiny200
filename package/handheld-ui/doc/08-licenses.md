# 08 许可证

## 应用代码

`handheld-ui` 应用代码使用 MIT 许可证：

- `src/LICENSE`
- 包声明：`HANDHELD_UI_LICENSE = MIT, MiSans license, Apache-2.0`
- 校验文件：`handheld-ui.hash`

## MiSans

MiSans 字体版权归小米公司所有。项目中的使用方式：

- 随固件嵌入 MiSans 字体子集
- 不单独分发字体文件
- 需要注明：

```text
本产品使用小米 MiSans 字体，版权归小米公司所有。
```

许可证摘要与官方链接：

- `src/LICENSE-MiSans.txt`

注意：

- MiSans 可免费商用
- 不能把字体文件作为独立产品再分发
- 修改/重新生成字体子集时，仍需保留版权声明

## Material Symbols

UI 图标和部分字形使用 Google Material Symbols Rounded：

- 许可证：Apache-2.0
- 文本：`src/LICENSE-MaterialSymbols.txt`
- 字体文件（构建机）：`output/assets/fonts/MaterialSymbolsRounded-*.ttf`

应用图标的前景图形由项目自行绘制，不直接使用小米版权图标资源。

## WiFi 固件与工具

- RTL8188ETV 使用 `rtl8188eufw.bin`，来自 Buildroot `linux-firmware`
  - 许可证文本：`LICENCE.rtlwifi_firmware.txt`
  - 这是 Realtek 的二进制固件，不是开源代码
- `wpa_supplicant`：BSD-3-Clause
- `iw`：ISC
- `wireless-regdb`：ISC/CC0（以包内许可证为准）

这些是系统级依赖，不属于 `handheld-ui` 应用代码。

## 壁纸

首页和应用页壁纸由项目脚本生成抽象渐变，不使用小米版权壁纸。

## 哈希文件

`handheld-ui.hash` 对当前许可证文件做 SHA-256 校验：

```text
LICENSE
LICENSE-MiSans.txt
LICENSE-MaterialSymbols.txt
```

旧的 `LICENSE-OFL.txt` 已不再使用，哈希文件已同步更新。

## 修改许可证文件时

如果更新了许可证文本：

```sh
sha256sum package/handheld-ui/src/LICENSE*
```

把新哈希写入 `handheld-ui.hash`，并确认 `HANDHELD_UI_LICENSE_FILES` 仍然
指向实际存在的文件。

## 相关文件

- `src/LICENSE`
- `src/LICENSE-MiSans.txt`
- `src/LICENSE-MaterialSymbols.txt`
- `handheld-ui.hash`
- `handheld-ui.mk`
