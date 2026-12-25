# 006 — 固件切换不再校验镜像，直接刷写

基于 005 复制后修改。目标：解除「只认识 EchoPod / FiiO 原厂镜像」的限制，`firmware` 文件夹里的第三方固件（如 GILB 的 `HIFIEC90.IMG`，`fw_size=0x450000`、`fw1_end=0`）也能直接安装。

## 改动

- `src/app/screens/firmware_screen.c` / `app.c`
  - 新增 `firmware_screen_ensure_folder()`，在 `start_up()` 启动时调用 `hal_dir_create("/:internal/firmware")`，EchoPod 一旦启动就会在机身存储根目录自动创建 `firmware` 文件夹（已存在则无操作）。
- `src/hal/include/hal/storage.h` + `platform/device/board/storage.c` + `platform/device/logic/fat_reserve.c`
  - 新 HAL `hal_dir_create(const char *path)`；FAT 层新增 `fat_create_directory()`（FAT16/FAT32/exFAT，支持多级路径，末级必须不存在为目录或已存在的目录）。
  - 模拟器 `platform/sim/sim_storage.c` 同样实现 `hal_dir_create()`（宿主机 `mkdir -p` 语义）；`tests/app/fake_hal.c` 增加记录与可控失败桩。
- `platform/device/board/update.c`
  - `update_install_firmware()`：不再调用 `updater_check()`，也不再判断 `UPDATE_ALREADY_INSTALLED` / `UPDATE_INVALID`；选中的文件只要是 4 + N×8 KiB 的尺寸就直接写 slot（仍会先保存当前 EchoPod 镜像到根目录）。去掉了 `show_refusal()` 和 `file_name()`。
  - `update_after_usb()`：根目录 `ECHOMINI.IMG` / `HIFIECnn.IMG` 同样不再校验，直接安装。
- `platform/device/logic/updater.c`
  - `updater_install()` 开头只保留长度检查（`source_chunk != NULL`、`size >= 4 + 8192` 且 `(size - 4) % 8192 == 0`），防止把 slot 0 擦成 `0xFFFFFFFF` 后读不到数据；不再做 header / CRC / layout / model 检查。

## 说明

- 校验逻辑本身（`updater_check` 等）仍在 `updater.c` 里，供既有 host 测试使用，只是设备端安装路径不再调用它。
- 没有校验后，往 `firmware` 里放错文件（非 `RKnanoFW` 镜像）会被原样写入两个 slot，设备将不能启动，需要用 maskrom 恢复。
- 保持 005 的 `save_return_image()`：安装前仍把当前 EchoPod 镜像写到内部存储根目录（`HIFIEC90.IMG` / `MINIV898.IMG`）。

## 产物

- `build/release/HIFIEC90.IMG`（= `MINIV898.IMG`），5,242,884 字节，md5 `5a55253d8a4f00f682e1ea5b228b4dc6`（含自动创建 `firmware` 文件夹改动后重新构建）。
- 尺寸：code window 156,840 / 157,292 B，start-up code 11,448 / 12,288 B，loaded total 432,376 / 437,600 B。

## 测试

- host：`test_fat_create` 18/18（新增目录创建用例）、`test_sim_storage` 10/10（新增目录创建用例）、`test_firmware_screen` 7/7（新增 `the_start_up_makes_the_firmware_folder`）、`test_app` 234/238（004 遗留失败不变）。
