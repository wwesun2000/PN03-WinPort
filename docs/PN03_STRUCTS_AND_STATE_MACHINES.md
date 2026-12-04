# P.N.03 (GPNE08) Internal Struct Layouts & Core State Machines

This reference documents verified GameCube RAM layouts, `SDA1::pG` (`&Global`, `0x801959C0`) field offsets, and core runtime state machines observed directly in P.N.03 (USA `GPNE08`, Rev.00, codename `MEKA`) decompilation snapshots and static recompilation units. Any sub-field not directly proven by the snapshots is explicitly marked `UNVERIFIED`.

## 1. Verified `SDA1::pG` (`Global` @ `0x801959C0`, 31,936 bytes) Offset Map

`SDA1::pG` is stored at `0x8026E754` and points to `&Global` (`0x801959C0`). During cold boot (`systemStartInit`, `0x8009C5B8`), all `31,936` bytes (`0x7CC0`) are zeroed. During soft reset (`systemRestartInit`, `0x8009C65C`), only `pG + 0x0100`..end (`31,680` bytes) is zeroed, intentionally preserving `pG + 0x0000..0x00FF`.

| Offset (Hex) | Offset (Dec) | Type | Verified Role | Observed In |
| :--- | :---: | :--- | :--- | :--- |
| `+0x0004` | `4` | `u32` | Persistent suit unlock bitmask / profile flags (preserved across soft reset) | `title_hl.cpp`, `config.cpp` |
| `+0x00F8` | `248` | `u32` | Persistent language / system display flags | `cockpit_hl.cpp`, `title_hl.cpp` |
| `+0x00FC` | `252` | `u32` | Soft-reset return marker (`1` written by `systemSoftReset` `0x8009D798`) | `main_sub_hl.cpp` |
| `+0x010E` | `270` | `u8` | Display / progressive / option mode byte | `main_hl.cpp`, `option_hl.cpp` |
| `+0x010F` | `271` | `u8` | Title screen boot sub-flag (`UNVERIFIED` exact bit meanings) | `title_hl.cpp` |
| `+0x011C` | `284` | `u32` | VI retrace wait cadence (`1` = 59.94Hz menus/FMV, `2` = 29.97Hz 3D gameplay) | `main_hl.cpp`, `main_sub_hl.cpp`, `gx_3d_interface.cpp` |
| `+0x0120` | `288` | `u32` | System render/sync flag word (`UNVERIFIED` individual bits) | `main_sub_hl.cpp` |
| `+0x0124` | `292` | `u32` | System & soft-reset control flags (set by `optionReset` / `SystemResetCheck`, tested by `main`) | `main_hl.cpp`, `main_sub_hl.cpp`, `option_hl.cpp`, `title_hl.cpp` |
| `+0x0128` | `296` | `u32` | Gameplay / HUD visibility & pause flags | `cockpit_hl.cpp` |
| `+0x0130` | `304` | `u32` | Suit / debug capability bitfield (bit `0x2000` = unlimited Energy Drive) | `config.cpp` |
| `+0x0148` | `328` | `u32` | THP movie active flag (bit `0x01000000` set in `ThpMovieOpen`; branches `main()` to `ThpMovieWait`) | `main_hl.cpp`, `main_sub_hl.cpp`, `cockpit_hl.cpp`, `thpmovie.obj` |
| `+0x0150` | `336` | `u32` | Input / gameplay pause flags (bit `0x00040000` freezes projectile updates in `BltMove`) | `pad_hl.cpp`, `blt.obj` |
| `+0x0154` | `340` | `u32` | Camera projection / mode state | `camera_hl.cpp` |
| `+0x02F4`..`+0x0400` | `756..1024` | `struct` | Active camera transform / frustum workspace (`UNVERIFIED` internal sub-layout) | `camera_hl.cpp` |
| `+0x6810` | `26640` | `s16` | Player current Barrier HP | `config.cpp` |
| `+0x6812` | `26642` | `s16` | Player max Barrier HP | `config.cpp` |
| `+0x6814` | `26644` | `s16` | Player current Suit Energy | `config.cpp` |
| `+0x6816` | `26646` | `s16` | Player max Suit Energy | `config.cpp` |
| `+0x681B..0x681E` | `26651..26654` | `u8/u16` | Mission / stage progression counters | `main_hl.cpp`, `title_hl.cpp`, `main_sub_hl.cpp` |
| `+0x6828` | `26664` | `u32` | Player Credits / Shop Points (max `9,999,999`) | `config.cpp` |
| `+0x6898` | `26776` | `u32[]` | Aegis Suit unlock & upgrade limit table | `config.cpp` |
| `+0x6A78..0x6A92` | `27256..27282` | `u8[]` | Options config (sound/BGM volume @ `+0x6A8F`, controller preset, vibration) | `main_hl.cpp`, `option_hl.cpp`, `pad_hl.cpp`, `thpmovie.obj` |
| `+0x7200` | `29184` | `u32` | Global non-THP frame counter (incremented every frame in `main()`) | `main_hl.cpp`, `launcher_main.cpp` |

---

## 2. Core State Machines

### 2.1 Main Loop & Pause -> Exit Game -> Title Screen Transition
```
[Cold Boot]
  __main() [.ctors] -> pG = &Global -> systemStartInit() [0x8009C5B8]
         |
         v
[Restart Entry: label_8009C4FC]  <------------------------------------+
  systemRestartInit() [0x8009C65C] (zeros pG+0x100..end)              |
  TaskExec(0, Title_task [0x800D7A58])                                |
         |                                                            |
         v                                                            |
[Per-Frame Loop: label_8009C510]                                      |
  if (*(pG + 0x148) == 0):                                            |
      Render_before -> PadRead -> Render -> FlipTransBuffer ->        |
      ClearOt -> pG->frame_cnt++ -> Scheduler -> Trans ->             |
      FadeControl -> CinescoMove -> DvdControl -> SndWatcher ->       |
      EprintfFlush -> Render_done                                     |
  else (THP Movie Active):                                            |
      PadRead -> ThpMovieWait -> DvdErrCheck                          |
         |                                                            |
         v                                                            |
[End-of-Frame Reset Check: label_8009C574]                            |
  SystemResetCheck() [0x8009D674]                                     |
    - Player confirms "Exit Game" in cOptionCtrl::optionReset()       |
      [0x800ABE24] -> sets soft-reset bit in *(pG + 0x124)            |
    - OR holds Start+X+B (0x1600 @ 0x8019E030) > 60 frames            |
    -> calls systemSoftReset() [0x8009D798]:                          |
         VISetBlack -> ThpMovieClose (if active) -> VibSetClear ->    |
         Snd_soft_reset_req/ck -> DvdAllReset -> *(pG + 0xFC) = 1     |
  if soft-reset triggered --------------------------------------------+
```

### 2.2 Suit Equip / Texture Reload / `GXInvalidateTexAll` Lifecycle
```
[Player Changes Suit (e.g. Prima Blazer -> Prima Fusion)]
  1. Update player combat stats & Energy Drive slots in RAM.
  2. Stream new suit texture + TLUT palette via DVDReadPrio/AsyncPrio + LzsDecode
     into the SAME reusable player texture RAM address (data_vaddr, tlut_vaddr).
  3. Call GXInvalidateTexAll() [0x80123748] / GXInvalidateTexRegion() [0x8012363C].
  4. Host Runtime (v2.5.0):
     - GX3DInterface increments tex_invalidation_gen_ (also bumped on DVDRead).
     - D3D11 & Vulkan clear per-frame dedup map and recompute 64-bit FNV-1a
       content hash over texture bytes + TLUT palette bytes.
     - New hash misses stale cache entry -> decodes & uploads Prima Fusion immediately.
```

### 2.3 Room/Door Transition, BGM Streaming & THP Movie Audio Lifecycle
- **Door / Area Transition BGM (`SND_STR`)**:
  - `Snd_main` (AX user callback) runs every 5ms DSP subframe (160 samples @ 32kHz).
  - Capcom's `SND_STR` streams ADPCM BGM through an 8-block ARAM ring buffer using `DVDReadAsyncPrio` -> `ARQPostRequest` (MRAM -> ARAM).
  - If `dvd_busy` / `aram_busy` completions are not flushed before `Snd_main` ticks, `dvd_read_req_cnt` exceeds 6 and aborts the BGM stream until the next mission.
  - Physical MRAM addresses (`OSCachedToPhysical`) must be normalized to `0x80xxxxxx` in `aram_dma_transfer()`, and EOF slices must return `0` (not `-1`) so track looping wraps cleanly.
- **Opening THP Movie Audio (`thpmovie.obj`)**:
  - `ThpMovieOpen` (`0x800D5BFC..0x800D5C1C`) calls `ThpAudioDecInit` (`0x800D6E78`), registers a non-AX `AIRegisterDMACallback` (`0x80111328`), and calls `AIInitDMA(buf, 640)` (`0x8011136C`) + `AIStartDMA()` (`0x80111404`).
  - `640` bytes = `160` stereo big-endian PCM16 samples = `5 ms` @ `32 kHz`.
  - Host `AudioAXInterface::step_audio_frame()` pumps the external AI DMA callback on every 160-sample subframe (3–4 times per 59.94Hz video frame) and mixes the PCM16 buffer directly into XAudio2.

### 2.4 Lock-On Target Indicator Projection & Widescreen HUD Coordinate Math
- **3D Perspective (`proj_type == 0`)**:
  - Patched DOL aspect constants (`0x80163D94`, `0x80163E60`, `0x8016B74C`) expand horizontal FOV cleanly to `16:9` (`1.7778f`) or `21:9` (`2.3333f`).
  - Viewport spans full EFB `[0, 0, efb_w, efb_h]`.
- **2D HUD (`proj_type == 1`)**:
  - Standard menus/cockpit gauges map `[0..640, 0..480]` into a centered 4:3 sub-rect (`ui_w = efb_h * 4/3`, `ui_x = (efb_w - ui_w) * 0.5`).
- **World-Projected Lock-On Reticles (`GX_LINES` / `GX_LINESTRIP` / Green Blended Ortho Quads)**:
  - `GX_LINES` and `GX_LINESTRIP` primitives are expanded into 2-triangle screen-space ribbon quads in `GX3DInterface::append_primitive_indices()` (replacing degenerate zero-area triangles).
  - In widescreen mode, Vulkan maps world-projected green/blended ortho target indicators to full EFB bounds with non-collapsing scissor guards and 16,384 dynamic UBO slots per frame for 100% parity with D3D11.
