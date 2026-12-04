# PN03_WinPort Work0008 Audit: GAME RESET & Locked Exit Door

## 1. `GAME RESET` in OPTIONS Not Returning to Title Screen (`bug_shot3_options_game_reset.jpg`)
### Exact PPC Trace
1. `cOptionCtrl::optionMenu` (`0x800AB7B4`) handles cursor index `4` (`GAME RESET`) on A-press (`0x0100`) by setting `*(r31 + 1) = 2` (entering `cOptionCtrl::optionReset`) and `*(r31 + 2) = 0`.
2. `cOptionCtrl::optionReset` (`0x800ABE24`):
   - State `0`: Calls `CMesCtrl::MesSet(&cMes, 6, 20, 360, 0x38E00004, 0, 0xDFDFBFFF)` (message ID 6: `"Reset the game and return to the title screen?\n<0b><17c><07>YES <07>NO<08>"`), calls `CMesWk::SetJump` 3x, advances state `*(r31 + 2)` to `1`.
   - State `1`: Polls `*(int8_t*)(&cMes + 4 + 7805)`:
     - `== 1` (YES): Executes `*(uint32_t*)(pG + 0x124) |= 0x08000000u`.
     - `== 2` (NO): Restores option menu (`*(r31 + 1) = 0`).
3. `SystemResetCheck` (`0x8009D674`) tests `*(pG + 0x124) & 0x08000000u` and calls `systemSoftReset` (`0x8009D798`).
4. `systemSoftReset` (`0x8009D798`):
   - Calls `DVDCheckDisk()` (`0x8010A2D8`, returns `1`), jumps to `loc_8009D800`.
   - Calls `ResetDebugAlloc`, `Snd_soft_reset_req` (`0x801394EC`), then **spins** on `while (Snd_soft_reset_ck() /* 0x80139504 */ != 0) { SndWatcher(); VIWaitForRetrace(); }`.
   - Sets `*(uint32_t*)(pG + 0xFC) = 1u` (`pG + 252`) to signal `main()` to restart at `Title_task`.

### Root Causes Found
1. **Invisible YES/NO Selection Cursor in Chinese Overlay (`localization_zh.cpp`)**: When `CMesWk::MesWorkTrans` was intercepted for message ID 6 (`<0b><17c><07>YES <07>NO<08>`), `clean_overlay_display_text` stripped the `<07>` selection markers and suppressed native cursor rendering, so the player could not see whether YES or NO was selected (defaulting to NO, which never sets `0x08000000u`). Fixed in `work0010` (`localization_zh.cpp`) by preserving native cursor visibility / highlighting the active `<07>` choice.
2. **Pre-`SystemResetCheck` Handling & `pG + 0xFC` Check (`launcher_main.cpp`)**: Checking `pG + 0x124 & 0x08000000u` and `pG + 0xFC != 0` *before* calling `SystemResetCheck` avoids risking a spin inside `systemSoftReset`'s `Snd_soft_reset_ck` loop while still invoking `SystemResetCheck` during normal play for Start+X+B soft reset.
3. **Companion SDK Hook (`work0009`, `dolphin_sdk_hle.cpp`)**: Added entry-point HLE hooks for `Snd_soft_reset_req` (`0x801394EC`) and `Snd_soft_reset_ck` (`0x80139504`, returning `0`) so `systemSoftReset` can never deadlock even if invoked directly.

## 2. Exit Door Remaining Closed After Clearing Enemies (`bug_shot4_exit_door_locked.jpg`)
### Audit Findings
- **Story-Locked Door Confirmation**: `bug_shot4_exit_door_locked.jpg` shows Vanessa facing a solid gray blast door with no unlock indicator strip. Per P.N.03's extracted Mission 01 dialogue (`assets/locales/zh_CN.json`):
  - `"The front hatch is locked.\nYou have to go through the hatch above you.<08>"`
  - `"How are you holding up?<08><04>There are 2 exits. But one of those is locked.<08>"`
  This is P.N.03's intentional story-locked / one-way blast door (players exit via the alternate/upper hatch; the locked door is unlocked in a later mission).
- **Cheat Flag Audit (`src/runtime/config.cpp`)**:
  - Audited `pG + 4 |= 0x60000000u` (NG+ suit unlock mask for Black #9 / Papillon #10) and `pG + 304 |= 0x00002000u` (Papillon unlimited energy flag read by `PlGaugeCheck`/`PlGaugeDown`) against `w08_02_DOOR_AND_ENEMY_CLEAR_SUSPECTS.txt` (`cObj00`, `cObj02`, `cObj05`, `cObj10`, `cEm45::GetSubEmNum`). Neither flag is read by room door unlock or enemy-clear state machines.
  - As a defensive improvement, gated `pG + 304 |= 0x00002000u` in `apply_runtime_cheats()` behind `game_suit_tbl_ready` so boot/title/soft-reset states are never touched prematurely.
