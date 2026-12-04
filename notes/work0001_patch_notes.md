# PN03_WinPort v2.5.0 — work0001 Patch Notes

## 1. BUG-01 Fix: `--no-gui` 59.94Hz / 29.97Hz Frame Limiter
- **Root Cause**: In `src/launcher/launcher_main.cpp` (line 689), `pace_live_frames` included `!no_gui`. Because `--no-gui` also sets `cfg.vsync = false`, CLI / RecompLauncher runs executed uncapped (~1600 FPS), crashing after the title prompt.
- **Fix**: Removed `!no_gui` from `pace_live_frames`:
  ```cpp
  const bool pace_live_frames = cfg.limit_fps_60 && !self_test && !no_limit && dump_frame_path.empty();
  ```
  `--no-gui` now paces cleanly at 59.94Hz / 29.97Hz via the QPC frame pacer and VI wait cadence unless `--no-limit` is explicitly passed.

## 2. BUG-06 Fix: "Exit Game" Not Returning to Main Menu
- **Root Cause**:
  1. In original GameCube `main()` (`0x8009C4DC`), every frame ends at `0x8009C574` by calling `SystemResetCheck()` (`0x8009D674`) and checking `*(uint32_t*)(pG + 0x124)` to jump back to `label_8009C4FC` (`systemRestartInit()` + `TaskExec(0, Title_task)`).
  2. Confirming "Exit Game" in `cOptionCtrl::optionReset()` (`0x800ABE24`) sets the soft-reset flag in `*(uint32_t*)(pG + 0x124)`. `SystemResetCheck()` calls `systemSoftReset()` (`0x8009D798`), which resets audio/DVD, writes `*(uint32_t*)(pG + 0xFC) = 1`, and sets the restart bit in `pG + 0x124`.
  3. `src/launcher/launcher_main.cpp` previously never dispatched `SystemResetCheck()` (`0x8009D674`) at the end of the frame and never handled the soft-reset transition back to `systemRestartInit()` (`0x8009C65C`) + `TaskExec(0, Title_task)` (`0x800A1B08`, `r4 = 0x800D7A58`).
- **Fix**:
  - Dispatched `SystemResetCheck` (`0x8009D674`) after `Render_done()` (`0x8009D3CC`) in `src/launcher/launcher_main.cpp`, detecting soft-reset activation and running `systemRestartInit()` (`0x8009C65C`), `flush_pending_hle_callbacks()`, widescreen aspect re-patch, mouse tracking reset, and `TaskExec(0, Title_task)`.
- **Companion Entry-Point HLE Hook Note (`src/runtime/dolphin_sdk_hle.cpp`, also included in `result0003`)**:
  ```cpp
  case 0x800F6920u: ctx.r[3] = 0u; return true; // OSGetResetButtonState
  case 0x800F6500u: ctx.r[3] = 0u; return true; // OSResetSystem
  ```

## 3. FEAT-01: 4K (3840x2160) Resolution Presets
- Added `3840x2160 4K (6x EFB)`, `3840x2160 4K (3x EFB)`, and `3840x2160 4K (1x Native EFB)` to `src/launcher/win32_cyber_launcher.cpp` with full JSON config roundtrip support.

## 4. FEAT-02: PC Keyboard Remapping & Optional Mouse Support
- Extended `RuntimeConfig` (`include/pn03_config.hpp`, `src/runtime/config.cpp`, `config/pn03_settings.json`) with 16 Win32 VK keyboard bindings (`kb_move_*`, `kb_cam_*`, `kb_btn_*`) and 3 mouse fields (`enable_mouse_controls`, `mouse_sensitivity`, `mouse_invert_y`).
- Added a clean `[ GAMEPAD ]` / `[ KB & MOUSE ]` tab toggle in Card 3 of `src/launcher/win32_cyber_launcher.cpp` with click-to-rebind keyboard capture (`WM_KEYDOWN`, `Esc` to cancel), `Reset Keyboard Defaults`, Mouse Look & Fire toggle, Invert Mouse Y toggle, and Mouse Sensitivity slider (`0.25x`–`3.00x`).
- Wired config-driven keyboard polling and optional Win32 cursor-delta + LMB/RMB/MMB mouse mapping into `PadXInputBridge::apply_keyboard_and_mouse_to_gc_pad()` in `src/runtime/pad_xinput.cpp`.
