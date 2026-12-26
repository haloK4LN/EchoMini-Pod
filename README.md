# EchoMini-Pod

适用于 **Snowsky（FiiO）Echo Mini 8 GB / 512 MB** 两个机型音乐播放器的第三方替换固件。
本项目基于 **[EchoPod](https://github.com/BasilSkyWalk/echopod)** 魔改而来，保留 EchoPod 的全部功能（Cover Flow 风格浏览器、机身曲库、专辑收藏、M3U 播放列表、Up Next 队列、主题、均衡器、蓝牙、USB DAC / MTP 等），并针对个人使用习惯做了修改。

> 非 FiiO 官方固件，与 FiiO / Snowsky 无关。

## 与上游的关系

- 上游项目：[BasilSkyWalk/echopod](https://github.com/BasilSkyWalk/echopod)（GPL-3.0-or-later）。
- 本项目基于 EchoPod 源码修改，目录中大部分代码来自上游及其致谢的 [ReChord](https://github.com/brnomt/ReChord) 社区研究，详见 `CREDITS.md`。
- 硬件资料、主题制作、使用说明等上游文档仍在 `docs/` 中（`docs/user-guide.md`、`docs/themes.md`、`docs/known-issues.md` 等）。

## 更新日志

### 008 — 随机播放无限循环（Shuffle 不再播完一轮就停）

- **无限随机**：Shuffle（Shuffle Songs / Shuffle Albums / Shuffle all / Random album）开着时，一轮播完后自动用新随机顺序开下一轮继续播，不再需要设 Repeat all。
- **下一曲也不停**：随机模式下按到最后一首的「下一曲」、快进越界、当前曲打不开被跳过，都会进入新一轮，而不是停在末尾。
- 随机模式下的 Repeat all 也改为每轮重新洗牌；Repeat one 与 Shuffle off 时的有序队列行为与 007 相同。

### 007 — 适配 512 MB 机型（8 GB / 512 MB 双机型支持）

- **固件切换列表按机型过滤**：8 GB 机型只显示 `HIFIEC*`，512 MB 机型只显示 `MINIV*`（不区分大小写），避免误选另一个机型的镜像。
- **安装前机型保护**：选中的文件名与当前机型不符时拒绝写入，提示 "{0} isn't a valid image for this player."（复用已有翻译，不新增字符串）；其它第三方文件名仍按 006 的规则直接刷写。
- 机型识别复用上游 `emmc.sd_nand`（eMMC = 8 GB，SD NAND = 512 MB），8 GB 机型行为与 006 一致。
- `publish.sh`：Release 同时上传 `HIFIEC90.IMG`（8 GB）与 `MINIV898.IMG`（512 MB，内容相同）。

### 006 — 固件切换不再校验镜像 + 自动创建 `firmware` 文件夹

- **固件切换不再校验镜像**：设置 → 系统 → 固件切换 选中的文件只要尺寸合法（`4 + N×8 KiB`）就直接写入两个固件槽，不再做 header / CRC / layout / 型号检查，因此可以刷入任意该设备可用的第三方固件（例如 GILB 的 `HIFIEC90.IMG`、FiiO 原厂镜像等）。
  - 安装前仍会把当前 EchoPod 镜像保存到机身存储根目录（`HIFIEC90.IMG`），保留切回 EchoPod 的能力。
  - ⚠️ 不再校验后，放错文件会原样写入并导致无法启动，只能用 maskrom 恢复，见 `docs/device-recovery.md`。
- **自动创建 `firmware` 文件夹**：EchoPod 启动时会自动在机身存储根目录创建 `firmware` 文件夹，刷好固件后无需手动建目录，直接把镜像放进去即可在“固件切换”里选择。
- 其它：本版 `firmware` 切片长度保护保留在 `updater_install()`（防止尺寸不符的镜像破坏固件槽）。

### 005 — 设置 → 系统 → 固件切换

- 新增 **Firmware switch** 菜单：列出机身存储 `/firmware/` 下的镜像文件（最多 8 个）；选中后第一次按 ▶ 提示 “Play again to install”，再按一次开始安装。
- 安装流程：先保存当前 EchoPod 镜像到机身存储根目录（`HIFIEC90.IMG` / `MINIV898.IMG` / `DP3_V998.IMG`），再写固件槽（先 slot 2 后 slot 1，每 8 KiB 回读校验），完成后自动重启。
- 支持 FiiO 原厂固件（`HIFIEC50/51.IMG` 等 8 GB 原厂镜像）；切到原厂后，原厂启动时会自动把根目录的 `HIFIEC90.IMG`（即切出时的 EchoPod 镜像）装回来，形成回程。

### 004 — 配置文件迁移 + 播放界面按键 + 全屏歌词

- 固件配置文件目录挪到机身存储，EchoPod 完全不依赖 TF 卡也能正常使用。
- 播放界面按键调整：点按 = 音量加减，长按 = 快进 / 快退，双击 = 上 / 下一曲。
- 设置 → 显示 新增 **全屏歌词** 选项：开启后歌词界面下方不再是歌曲信息，而是整屏歌词。
- 其它细节调整。

### 003 — 歌词滚动速度

- 设置中支持调整歌词横向滚动速度，共 3 档（慢 / 正常 / 快）。

### 002 — 从歌曲文件提取内嵌歌词

- 没有外挂同名 `.lrc` 时，从音频文件内嵌标签中提取歌词（MP3 ID3v2 `USLT`、FLAC `LYRICS`、MP4 `©lyr` 等），带时间戳的歌词同样可以同步滚动。
- 删除诊断（Diagnostics）功能及其页面，释放 Flash / 代码空间。

### 001 — 基线

- 上游 EchoPod 原版，未做修改。

## 安装 / 刷写

首次安装（在原厂固件下）和救砖见 `docs/device-install.md`、`docs/device-recovery.md`。

已经在用 EchoPod 时切换固件：

1. 把要刷的镜像拷到机身存储的 `firmware` 文件夹（006 起该文件夹会在开机时自动创建）：8 GB 机型用 `HIFIEC*.IMG`（如 `HIFIEC90.IMG`），512 MB 机型用 `MINIV*.IMG`（如 `MINIV898.IMG`）。列表会自动隐藏另一个机型的文件名，选错文件名也会被拒绝。
2. 设置 → 系统 → 固件切换，选中镜像，连按两次播放键。
3. 安装前会自动把当前 EchoPod 镜像备份到机身存储根目录；安装完成后自动重启。

> 006 起不校验镜像内容，请确认文件确实是该设备可用的固件，否则只能通过 maskrom 恢复。

## 下载

GitHub Releases 中提供每个版本的 release 镜像：`HIFIEC90.IMG`（Echo Mini 8 GB）与 `MINIV898.IMG`（Echo Mini 512 MB），两者内容相同，只是文件名不同（各机型只认自己的文件名）。

## 构建

```sh
cmake --preset release
cmake --build --preset release
```

产物：`build/release/HIFIEC90.IMG`（8 GB 机型）与 `build/release/MINIV898.IMG`（512 MB 机型），5,242,884 字节，内容相同。需要 `arm-none-eabi-gcc`（带 newlib 头文件）、CMake 与 Python 3。

模拟器与更详细的构建说明见上游 `README.md` 的历史版本或 [BasilSkyWalk/echopod](https://github.com/BasilSkyWalk/echopod)。

## 许可与致谢

- 本项目与 EchoPod 相同，采用 **GPL-3.0-or-later**，见 `LICENSE`。
- 上游：[EchoPod](https://github.com/BasilSkyWalk/echopod) by BasilSkyWalk。
- 硬件研究：[ReChord](https://github.com/brnomt/ReChord) 等，详见 `CREDITS.md`。
