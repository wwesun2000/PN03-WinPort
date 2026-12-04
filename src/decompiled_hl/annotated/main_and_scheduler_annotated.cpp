// ============================================================================
// P.N.03 (GPNE08, Rev.00, Codename MEKA) — Annotated High-Level C++ Reference
// Module: Main Boot Flow, Task Scheduler, and Exit Game -> Title Soft Reset
// Sources: main_hl.cpp, main_sub_hl.cpp, option_hl.cpp, title_hl.cpp
// Note: Non-breaking readable reconstruction for maintenance & porting.
//       All addresses and pG offsets verified against GPNE08 snapshots;
//       unknown/unverified fields are explicitly tagged UNVERIFIED.
// ============================================================================
#pragma once
#include <cstdint>

namespace pn03::annotated {

// Global singleton pointed to by SDA1::pG (0x8026E754 -> &Global @ 0x801959C0, size 31,936 bytes)
struct GlobalStateLayout {
    // [0x0000..0x00FF]: Preserved across systemRestartInit() soft resets (memset starts at +0x100)
    // +0x0004 (u32): Suit unlock bitmask / persistent profile flags (verified in title_hl.cpp & cheats)
    // +0x00F8 (u32): Active game/language state flags (cockpit_hl.cpp, title_hl.cpp)
    // +0x00FC (u32): Soft-reset return marker; set to 1 by systemSoftReset() [0x8009D798]

    // [0x0100..0x7CB0]: Zeroed on every systemRestartInit() [0x8009C65C] (31,680 bytes)
    // +0x010E (u8) : Screen / progressive / option state byte (main_hl.cpp, option_hl.cpp)
    // +0x010F (u8) : Title / boot sub-flag (title_hl.cpp)
    // +0x011C (u32): VI retrace wait cadence (1 = 59.94Hz menus/FMV, 2 = 29.97Hz 3D gameplay)
    // +0x0120 (u32): System timing / render state (main_sub_hl.cpp)
    // +0x0124 (u32): System & reset flags (bitmask tested by main(), SystemResetCheck(), optionReset())
    // +0x0128 (u32): Gameplay / HUD pause flags (cockpit_hl.cpp)
    // +0x0130 (u32): Suit / debug capability flags (bit 0x2000 = infinite energy drive flag)
    // +0x0148 (u32): THP movie active flag (nonzero -> main() takes ThpMovieWait() branch; bit 0x01000000 set in ThpMovieOpen)
    // +0x0150 (u32): Pad / input lock flags (pad_hl.cpp, blt.obj)
    // +0x0154 (u32): Camera mode / projection state (camera_hl.cpp)
    // +0x6810 (s16): Current Player Barrier HP (runtime cheats / player status)
    // +0x6812 (s16): Max Player Barrier HP
    // +0x6814 (s16): Current Suit Energy
    // +0x6816 (s16): Max Suit Energy
    // +0x681B..0x681E: Mission / stage progression counters (main_hl.cpp, title_hl.cpp)
    // +0x6828 (u32): Player Credits / Shop Points
    // +0x6898 (u32): Suit Upgrade / Unlock table base
    // +0x6A8E..0x6A92: Audio volume / control configuration bytes (main_hl.cpp, option_hl.cpp, pad_hl.cpp)
    // +0x7200 (u32): Global per-frame tick counter (incremented every non-THP frame in main())
};

// ----------------------------------------------------------------------------
// [0x8009C4DC] main(void) — Original GameCube Entry & Infinite Game Loop
// ----------------------------------------------------------------------------
// 1. Calls __main() [0x800ED768] to run static C++ .ctors (48 constructors).
// 2. Binds SDA1::pG = &Global (0x801959C0) and runs systemStartInit() [0x8009C5B8]:
//    - memset(pG, 0, 31936)
//    - OSInit [0x800EF76C], OSInitAlarm [0x800F0178], VIInit [0x8010CC48]
//    - VISetPostRetraceCallback(postVSyncCallback [0x8009C58C])
//    - LCEnable, DvdInit [0x8007B5D4], CARDInit [0x80115508]
//    - RenderInit [0x800D9CF0], SystemMemInit [0x8009C958], SchedulerInit [0x800A1800]
//    - RndInit, Render_init [0x8009D098], SndInit [0x800CB2D4], EprintfInit [0x80081C04]
// 3. Soft-Reset Restart Label (label_8009C4FC):
//    - Calls systemRestartInit() [0x8009C65C]:
//      * PadInit [0x800ACBEC]
//      * memset(pG + 0x100, 0, 31680)  <-- preserves pG[0x00..0xFF], including pG+0xFC!
//      * MemAllocReplace(pMainMem, 0x817E0000), SoundAllocInit, systemWorkInit,
//        PrimBuffInit, SchedulerTaskInit, InitOt, SndInit2
//    - Queues Title_task [0x800D7A58] via TaskExec(0, &Title_task) [0x800A1B08].
// 4. Per-Frame Loop (label_8009C510):
//    - If *(u32*)(pG + 0x148) == 0 (Normal Gameplay / Menu Frame):
//        Render_before [0x8009D2B0]
//        PadRead       [0x800ACC2C]
//        Render        [0x800D9D10]
//        FlipTransBuffer [0x8009D00C]
//        ClearOt       [0x800DC780]
//        (*(u32*)(pG + 0x7200))++
//        Scheduler     [0x800A18E4]   <-- runs active tasks (Title, GameTask, Option, etc.)
//        Trans         [0x800D91CC]
//        FadeControl   [0x80094480]
//        CinescoMove   [0x800731DC]
//        DvdControl    [0x8007B9BC]
//        SndWatcher    [0x800CBFB8]
//        EprintfFlush  [0x80081BE0]
//        Render_done   [0x8009D3CC]
//    - Else (THP FMV Playback Active):
//        PadRead       [0x800ACC2C]
//        ThpMovieWait  [0x800D78AC]
//        DvdErrCheck   [0x8007BD5C]
// 5. End-of-Frame Reset Check (label_8009C574):
//    - SystemResetCheck() [0x8009D674]:
//      * Polls OSGetResetButtonState() [0x800F6920] (hardware Reset button)
//      * Checks Start+X+B combo (0x1600 == 5632 @ 0x8019E030) held > 60 frames
//      * Checks soft-reset bit in *(u32*)(pG + 0x124) (set by cOptionCtrl::optionReset [0x800ABE24]
//        when the player confirms "Exit Game" in Pause/Options!)
//      * Calls systemSoftReset() [0x8009D798]:
//          VISetBlack(1), VIFlush, VIWaitForRetrace, GXDrawDone
//          If THP active (pG + 0x148 != 0): ThpMovieClose [0x800D5CF0]
//          VibSetClear [0x800AD4C4], ResetDebugAlloc, Snd_soft_reset_req/ck, DvdAllReset
//          Sets *(u32*)(pG + 0xFC) = 1 and flags restart bit in *(u32*)(pG + 0x124)
//    - If *(u32*)(pG + 0x124) indicates soft-reset restart:
//        goto label_8009C4FC (systemRestartInit + TaskExec(0, Title_task))!
//
// Porting Note (v2.5.0 BUG-06 Fix):
//   WinPortApplication::run_frames() in src/launcher/launcher_main.cpp now mirrors step 5
//   after Render_done() by dispatching SystemResetCheck (0x8009D674) and executing
//   systemRestartInit (0x8009C65C) + TaskExec(0, Title_task [0x800D7A58]) on soft reset.

} // namespace pn03::annotated
