# PN03_WinPort Work0009 Audit: Opening Cutscene THP Audio & Deadlock-Free Decode Pump

## 1. Exact Opening Cutscene Audio Path (`w09_02_OPENING_MOVIE_AND_SND_SUSPECTS.txt`)
The opening teleportation cutscene uses Capcom's THP movie player (`ThpMovieOpen` @ `0x800D594C`), which builds a 3-stage OSThread + OSMessageQueue pipeline:
1. `ThpReadInit` (`0x800D7424`) -> `ReadThread` (`ThpFileRead` @ `0x800D74F0`) reads THP frames from DVD and pushes `THPReadBuff*` into `ReadedBufferQueue` (`0x801C7560`).
2. `ThpAudioDecInit` (`0x800D6E78`) -> `AudioDecodeThread` (`ThpAudioDecoder` @ `0x800D6F70`) registers `ThpAudioCallback` (`0x800D704C`) via `AIRegisterDMACallback` (`0x80111328`), then loops:
   - `PopReadedBuff` (`0x800D75C0`) from `ReadedBufferQueue` (`0x801C7560`)
   - `ThpAudioDecode` (`0x800D6F98`) -> `PopFreeAudioBuff` (`0x800D7338`, `FreeAudioBufferQueue` `0x801C7420`) -> `THPAudioDecode` (`0x801369BC`) -> `PushDecodedAudioBuff` (`0x800D73DC`, `DecodedAudioBufferQueue` `0x801C7440`)
   - `PushReadedBuff2` (`0x800D76BC`) into `ReadedBufferQueue2` (`0x801C7580`)
3. `ThpAudioCallback` (`0x800D704C`) flips `pM->cur_buf ^= 1`, calls `AIInitDMA(audio_buf[cur_buf], 640)`, and mixes 160 stereo samples via `thpMixAudio` (`0x800D70E0`) popping from `DecodedAudioBufferQueue` (`0x801C7440`).

## 2. Why Opening Cutscene Audio Was Completely Silent
1. **`hle_OSCreateThread` vs `step_ready_coop_threads` Skip**: `hle_OSCreateThread` initialized `t->sleep_queue = thread_va + (808u - 16u)` for *all* threads, causing `step_ready_coop_threads()` to classify `AudioDecodeThread` as a Capcom `Task` thread and skip it forever.
2. **Thread Startup Order + Non-Blocking `OSMessageQueue`**: `ThpMovieOpen` starts `AudioDecodeThread` *before* `ReadThread`. Because `hle_OSReceiveMessage` is non-blocking (required to avoid deadlocking Capcom `Task` coroutines during NEW GAME loading), `ThpAudioDecoder` could not block-wait on `ReadedBufferQueue`, leaving `DecodedAudioBufferQueue` permanently empty so `thpMixAudio` output pure zeros.
3. **Single-Buffered `AIInitDMA`**: `AIInitDMA` overwrote the active playing DMA buffer immediately instead of latching into shadow next-block registers (`ai_next_dma_addr_` / `ai_next_dma_len_`), and `AIStartDMA` did not fire the initial `ThpAudioCallback` to prime the second half of the double buffer.

## 3. Deadlock-Free Fix Implemented
- **`pump_thp_audio_decode_if_ready(ctx, mem)` (`dolphin_sdk_hle.cpp`)**:
  - Synchronously drains up to 4 ready frames whenever `ReadedBufferQueue` (`0x801C7560`) and `FreeAudioBufferQueue` (`0x801C7420`) are both non-empty, calling verified entry point `ThpAudioDecode` (`0x800D6F98`) and forwarding to `ReadedBufferQueue2` (`0x801C7580`).
  - Called from `step_ready_coop_threads()`, `hle_OSResumeThread` (for `ThpAudioDecoder` `0x800D6F70`), `AIStartDMA`, and immediately before every `ThpAudioCallback` (`0x800D704C`) invocation.
  - Preserves non-blocking `OSMessageQueue` and NEVER steps Capcom `Task` threads (NEW GAME loading fix 100% preserved).
- **Double-Buffered AI DMA Latching (`pn03_audio_ax.hpp` & `audio_ax_hle.cpp`)**:
  - Added `ai_next_dma_addr_`, `ai_next_dma_len_`, `ai_has_next_dma_` shadow registers; `AIInitDMA` programs the next block and `step_audio_frame` latches it atomically when the active block finishes.
- **Companion Cross-Batch Fixes**:
  - `ARStartDMA` (`0x80111DC4`) calls `global_gx_3d_interface().invalidate_texture_cache()` on ARAM->MRAM transfers (`type != 0`) for `work0007` suit swaps.
  - Added verified entry-point hooks `Snd_soft_reset_req` (`0x801394EC`) and `Snd_soft_reset_ck` (`0x80139504` -> `0`) for `work0008` GAME RESET.
