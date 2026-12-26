# 008 — 随机播放无限循环（Shuffle 不再播完一轮就停）

基于 007 复制后修改。目标：开着 Shuffle（Shuffle Songs / Shuffle Albums / Shuffle all / Random album）时，一轮播完后自动重新洗牌继续播，不再需要额外设 Repeat all。

## 改动

- `src/playback/include/playback/play_queue.h` + `src/playback/play_queue.c`
  - 新增 `play_queue_shuffled()`：队列是否正在随机（`plan.shuffle != SHUFFLE_OFF`，含朗读模式强制关卡的判断）。
  - 新增 `play_queue_new_round()`：为随机队列开新一轮——用新随机种子（由上一轮种子派生）重建洗牌顺序，并随机挑一个与当前不同的起点（歌曲模式下是随机曲目、专辑模式下是随机专辑的第一首），把游标放回 1/总数，同时写好 `anchor_position` 提示，重建保持 `play_queue_build()` 的既有约束（一轮仍覆盖全部曲目/专辑）。
- `src/engine/player.c`
  - `finish_track()`：随机队列播到最后一首（没有预排下一首）时不再进 idle，而是直接开新一轮继续播；非随机队列行为不变。
  - `move_and_start()`：正向越过队尾时若 `play_queue_new_round()` 成功就用新一轮的起点，所以「下一曲」按到最后一首、快进越界、当前曲打不开被跳过，都会进入新一轮而不是停在末尾。
  - 新增 `forward_loop()`：随机模式下 Repeat all 也改走新一轮（每轮重新洗牌），有序队列的 Repeat all 仍按原样回绕；`player_skip()` / `player_jump()` / `finish_track()` 统一使用。
- 行为说明：
  - Shuffle 开着时不需要 Repeat all，会一直随机播下去；单曲/单专辑的随机队列也能循环（退化为一直重复）。
  - Repeat one 仍只重复当前曲目；Shuffle off 时排队的停止 / 回绕行为与 007 完全一致。
  - 新一轮起点随机，不保证与上一首不同（小概率等于刚播完的那首，曲目/专辑越少越容易遇到）。
  - 从 Up Next 排队的曲目仍优先于队列（原有行为不变）。

## 测试

- host（`/tmp/host008`，clang）：`test_play_queue` 29/29（新增 `a_shuffled_queue_starts_a_new_round_after_its_last_track`、`an_ordered_queue_does_not_start_rounds`、`an_album_shuffle_starts_a_new_round_of_albums`）；`test_player` 55/55（新增 `shuffled_playback_starts_a_new_round_instead_of_stopping`（连播 12 首不进 idle）、`skipping_forward_at_the_end_of_a_shuffle_starts_a_new_round`）；`test_browse_screen` 14/14、`test_up_next_screen` 14/14、`test_resume_state` 9/9、`test_cover_flow_order` 7/7、`test_spoken_word` 25/25；`test_app` 234/238（与 007 相同的 4 个 004 遗留失败）。
- 模拟器实测（`./run-sim.sh 008 --headless --frames 3300 --keys play`，TF 卡放 3 首 2 秒 FLAC）：52 秒后仍在播放（Now Playing 显示曲目与进度）；同条件下的 007 早已停住。

## 产物

- `build/release/HIFIEC90.IMG` 与 `build/release/MINIV898.IMG`（内容相同），5,242,884 字节，md5 `8f65dfbb04bb2d74eb54294af0e8e9a3`，crc `0x61e8d0d1`。
- 尺寸：code window 157,168 / 157,292 B（124 free），loaded total 432,704 / 437,600 B（4,896 free），resident tables 18,420 / 18,432 B（12 free），rescan overlay 85,944 / 86,016 B（72 free），.high_ram 69,276 / 72,192 B（2,916 free）。
- 未新增界面字符串，语言包不变。
