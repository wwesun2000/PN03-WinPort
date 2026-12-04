// ============================================================================
// P.N.03 (GPNE08, Rev.00, Codename MEKA) — Annotated High-Level C++ Reference
// Module: 3D Camera Frustum, Widescreen Aspect Patching & Cockpit/Reticle HUD
// Sources: camera_hl.cpp, cockpit_hl.cpp, gx_3d_interface.cpp, pn03_host_common.hpp
// ============================================================================
#pragma once
#include <cstdint>

namespace pn03::annotated {

// ----------------------------------------------------------------------------
// 3D Camera & Perspective Projection Pipeline (camera.obj)
// ----------------------------------------------------------------------------
// Verified entry points from camera_hl.cpp:
// - [0x8001A560] CameraSetProjection(u32 cam_idx)
// - [0x8001A5B4] CameraCurrentProjection(void)
// - [0x8001A6F0] CameraInit(void)
// - [0x8001A770] CameraMove(void)
// - [0x8001A794] CameraUpdate(void)
// - [0x8001AB54] CameraViewFrustumPtr(tagCAMERA*)
// - [0x8001AB60] CameraGetUpVector / [0x8001AB7C] CameraGetLookVector / [0x8001AB98] CameraGetRightVector
//
// Verified DOL 4:3 Perspective Aspect Constants (patched at boot & soft-reset):
//   0x80163D94 (f32): ViewInitPerspective / camera aspect constant (default 4/3 = 1.333333f)
//   0x80163E60 (f32): C_MTXPerspective primary aspect constant (default 4/3)
//   0x8016B74C (f32): Secondary frustum / culling aspect constant (default 4/3)
//
// Widescreen Separation Contract:
//   - 3D perspective batches (proj_type == 0): rendered across FULL EFB width
//     (e.g. 16:9 or 21:9) with aspect constants patched to target_aspect.
//   - 2D HUD / Menu ortho batches (proj_type == 1): constrained to centered 4:3
//     EFB sub-rect via compute_2d_ortho_efb_bounds(efb_w, efb_h, full_efb=false)
//     so 2D UI elements never stretch horizontally.
//   - EXCEPTION — World-Projected 2D Overlays & Effects (full_efb=true):
//     1. Fullscreen fade/glare/bloom quads (should_ortho_batch_fill_efb).
//     2. Depth-tested world-space ortho particles (z_enable && !z_write).
//     3. Green target lock-on indicators / reticles projected from 3D enemy
//        world positions into screen space under widescreen (fixed in v2.5.0
//        work0002 for Vulkan parity + GX_LINES/GX_LINESTRIP quad expansion).

// ----------------------------------------------------------------------------
// Cockpit / HUD State Machine (cockpit.obj — cCockpitWk)
// ----------------------------------------------------------------------------
// Verified entry points from cockpit_hl.cpp:
// - [0x800753D4] cCockpitWk::CockpitInit()
// - [0x800753F0] cCockpitWk::CockpitRoomInit()  <-- re-initializes room HUD on door transitions
// - [0x80075478] cCockpitWk::CockpitMove()      <-- updates timer, enemy count, combo meter, score
// - [0x800754D8] cCockpitWk::CockpitTrans()     <-- submits HUD quads to GX ordering table (OT)
// - [0x80075CA4..0x8007651C] cCockpitWk::combo* <-- Combo On / Active / Point / Line animations
// - Reads pG + 0x00F8 (language/HUD flags), pG + 0x0128 (pause/HUD hide flags),
//   and pG + 0x0148 (THP movie flag — suppresses HUD during FMV playback).

} // namespace pn03::annotated
