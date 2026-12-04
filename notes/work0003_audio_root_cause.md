# PN03_WinPort v2.5.0 — work0003 Audio Root Cause Analysis & Verification

## Strict Compliance Audit
- **Entry-Point-Only HLE Hooks**: Confirmed ZERO non-entry hooks added. All HLE cases (`0x8011136C` `AIInitDMA`, `0x80113F70` `ARQPostRequest`, `0x801061AC` `DVDReadAsyncPrio`, `0x8010629C` `DVDReadPrio`, `0x800F6500` `OSResetSystem`, `0x800F6920` `OSGetResetButtonState`) target verified symbol entry points in `re_data/meka_symbols_full.json`.

## 1. BUG-03A: Level BGM Cuts Out on Door / Area Transitions
- **Root Causes**:
  1. `AudioAXInterface::aram_dma_transfer()` rejected physical GameCube MRAM addresses (`< 0x80000000`) passed from `ARQPostRequest` / `ARStartDMA` via `OSCachedToPhysical()`, silently dropping ARAM ring refills.
  2. During room/door loads, `DvdControl` queued `DVDReadAsyncPrio` / `ARQPostRequest` completions that were not drained before `step_audio_frame()` ran `Snd_main` ticks, leaving `SND_STR`'s `dvd_busy` / `aram_busy` flags set until `dvd_read_req_cnt >= 6` aborted the BGM stream.
  3. `hle_DVDReadAsyncPrio()` returned `-1` (fatal DVD error) instead of `0` on clean EOF reads at the end of a stream file.
- **Fixes**:
  - Added `AudioAXInterface::normalize_gc_ram_vaddr()` (maps `0x00000000..0x017FFFFF` and `0xC0000000..0xC17FFFFF` to `0x80000000..0x817FFFFF`) and applied it in `aram_dma_transfer()`.
  - Flushed pending HLE callbacks at the start of `step_audio_frame()` BEFORE executing `ax_ticks`.
  - Returned `0` (clean EOF) on valid-entrynum EOF slices in `hle_DVDReadAsyncPrio` and `hle_DVDReadPrio`.

## 2. BUG-03B: BGM Tracks Do Not Loop Cleanly at Track End
- **Root Cause**:
  - When a looping DSP-ADPCM voice wrapped at `end_addr` -> `loop_addr` in `mix_voices_locked()` (`wrap_to_loop` and `wrapped_on_entry`), `hv.prev_sample` and `hv.cur_sample` were not synchronized with `AXPBADPCMLOOP` (`loop_yn2`, `loop_yn1`), and zeroed loop-history fields (clean silence loop points) leaked stale end-of-track decoder history into the loop start.
- **Fix**:
  - Updated `wrap_to_loop()` and `wrapped_on_entry` in `src/runtime/audio_ax_hle.cpp` to always synchronize `pred_scale`, `hist1`, `hist2`, `prev_sample`, `cur_sample`, and invalidate `decoded_valid` so the ADPCM block header at `loop_addr` decodes cleanly on every loop wrap.

## 3. BUG-04: Opening THP Video (Vanessa Teleporting) Plays With NO Audio
- **Root Causes**:
  1. `ThpMovieOpen` (`0x800D5C04..0x800D5C1C`) calls `ThpAudioDecInit`, `AIInitDMA(buf, 640)` (640 bytes = 160 stereo PCM16 samples = 5ms @ 32kHz), and `AIStartDMA()`. `AIInitDMA` did not normalize physical addresses (`OSCachedToPhysical`), causing `mix_ai_dma_locked()` to reject the buffer.
  2. `step_audio_frame()` only checked `ai_dma_read_off_ >= ai_dma_len_` ONCE per video frame (16.68ms) instead of every 160-sample (5ms) subframe, starving `ThpAudioDecode`'s double-buffer DMA callback by ~3.4x.
  3. `mix_ai_dma_locked()` skipped the entire DMA buffer whenever the first 64 bytes were zero (silent fade-in / initial frame).
- **Fixes**:
  - Normalized `ai_dma_addr_` in `AIInitDMA` and `mix_ai_dma_locked()`.
  - Removed the 64-byte leading-zero skip in `mix_ai_dma_locked()` and isolated external (THP) AI DMA mixing from AX internal DMA.
  - Added `service_external_ai_dma_callback()` inside every 160-sample subframe of `step_audio_frame()` (including when AX ticks are inactive during FMV), driving THP audio DMA callbacks at authentic 32kHz / 5ms cadence.

## Companion Hooks Included in `src/runtime/dolphin_sdk_hle.cpp`
- `work0002` (BUG-05): Calls `global_gx_3d_interface().invalidate_texture_cache()` after DVD reads overwrite RAM.
- `work0001` (BUG-06): Added entry-point HLE hooks for `OSResetSystem` (`0x800F6500`) and `OSGetResetButtonState` (`0x800F6920`).

## Local Verification Checklist (AGY)
- [ ] Boot P.N.03 opening THP teleportation movie and confirm synchronized stereo audio plays throughout.
- [ ] Play Mission 01, pass through 5+ doors / area transitions, and confirm BGM never cuts out.
- [ ] Idle in an active mission room until the BGM track reaches its end (~2–3 min) and confirm seamless looping.
