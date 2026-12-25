# 007 — 适配 512 MB 机型（8 GB / 512 MB 双机型支持）

基于 006 复制后修改。目标：确认并补齐 8 GB（eMMC）与 512 MB（SD NAND）两个机型的支持，让 005/006 新增的自定义功能在两款机器上都行为正确。

## 支撑性结论（确认阶段）

上游 EchoPod 0.14.0 起已支持 512 MB 机型，006 完整继承了这些代码：

- `platform/device/board/emmc.c`：`emmc_start()` 先按 eMMC 启动，CMD1 连续 10 次无应答后改用 `sd_card_init()`（SD NAND），`emmc_is_sd_nand()` 标记机型。
- `platform/device/board/update.c`：512 MB 机型（`info.sd_nand`）根目录找 `MINIVnnn.IMG`（000–999），安装前保存的当前镜像名为 `MINIV898.IMG`；8 GB 找 `HIFIECnn.IMG`（00–97），保存名为 `HIFIEC90.IMG`。
- `platform/device/logic/updater.c`：`UpdateStorage.small_model` 参与原厂镜像的机型标记校验（`HIFIEC00IMG` / `MINIV100IMG` 标记，互斥）。
- `platform/device/board/power.c`：SD NAND 机型使用不同的关机流程（电源键可再次开机）。
- 构建产物同时生成 `HIFIEC90.IMG` 与内容相同的 `MINIV898.IMG`。

但 005/006 的自定义改动有两个与机型相关的缺口：

1. `firmware_screen.c` 列出 `/firmware/` 时不过滤文件：未过滤时 8 GB 机器上也会看到 512 MB 机型的 `MINIVxxx.IMG`，512 MB 机器上也会看到 8 GB 机型的 `HIFIECxx.IMG`，选错后 006 又不校验镜像，会直接写坏固件槽。
2. 设备端没有任何地方向 app 暴露当前机型，UI 无法按机型过滤。

## 改动

- `src/hal/include/hal/storage.h` + `platform/device/board/storage.c`
  - 新增 `bool hal_storage_small_model(void)`：返回 `emmc_start(&info) && info.sd_nand`（8 GB = false，512 MB = true）。
  - `platform/sim/sim_storage.c` 实现为恒 `false`；`tests/app/fake_hal.c/.h` 增加 `fake.small_model` 与 `fake_hal_set_small_model()`。
- `src/app/screens/firmware_screen.c`
  - 固件切换列表按机型过滤：8 GB 机型（eMMC）隐藏 512 MB 机型的 `MINIV*` 文件，512 MB 机型（SD NAND）隐藏 8 GB 机型的 `HIFIEC*` 文件（前缀比较不区分大小写）。其它文件名（如 `ECHOMINI.IMG`）照常显示。
- `platform/device/board/update.c`
  - `update_install_firmware()` 增加最后一道机型保护：文件名与当前机型不符（512 MB 机型选了 8 GB 机型的 `HIFIEC*`、8 GB 机型选了 512 MB 机型的 `MINIV*`）时拒绝写入，提示沿用既有字符串 `STR_UPDATE_INVALID_IMAGE`（"{0} isn't a valid image for this player."，已有 19 种语言翻译，未新增字符串，避免俄语/乌克兰语语言包超过 12,288 字节上限）。
  - 该检查只按文件名，不恢复 006 已取消的 header/CRC 校验；其它第三方文件名仍直接刷写。
- `publish.sh`：Release 同时上传 `HIFIEC90.IMG`（8 GB）与 `MINIV898.IMG`（512 MB），缺任一镜像即触发构建。
- `tests/app/test_firmware_screen.c`：`the_firmware_folder_is_listed` 改为断言 8 GB 机型只列出 `HIFIEC40.IMG`；新增 `the_512_mb_model_lists_only_miniv_files`（512 MB 机型列出 `MINIV400.IMG`、`miniv898.IMG`，过滤 `HIFIEC40.IMG`、`hifiec90.img`）。
- `README.md`：机型说明与更新历程补充 007。
- 为消除误读，`firmware_screen.c` 与 `update.c` 的机型判断改为显式分支并加注释：512 MB 机型（`small_model` / SD NAND）用 `MINIV*`，8 GB 机型（eMMC）用 `HIFIEC*`。

## 说明

- 未新增任何机型探测逻辑，直接复用上游 `emmc.sd_nand`；8 GB 机型行为与 006 完全一致。
- 512 MB 机型的 `MINIV898.IMG` 与 `HIFIEC90.IMG` 字节相同，仅文件名不同（上游约定：512 MB 原厂固件只认 `MINIVnnn.IMG`）。
- 未在真机验证；512 MB 机型没有实机，仅完成 host 测试与 release 构建。

## 产物

- `build/release/HIFIEC90.IMG` 与 `build/release/MINIV898.IMG`（内容相同），5,242,884 字节，md5 `aae1284db1072b9889c472b90e2c468b`。
- 尺寸：code window 156,944 / 157,292 B（348 free），loaded total 432,480 / 437,600 B（5,120 free），start-up code 11,448 / 12,288 B，USB overlay code 19,520 / 65,536 B，crc `0x120f14bb`。

## 测试

- host（`/tmp/host007`）：`test_firmware_screen` 8/8（新增 `the_512_mb_model_lists_only_miniv_files`）、`test_sim_storage` 10/10、`test_fat_create` 18/18、`test_language_packs` 5/5、`test_i18n` 6/6、`test_app` 234/238（004 遗留失败不变）。
- `lang_pack.py --check` 通过（未新增字符串，各语言包体积不变）。
