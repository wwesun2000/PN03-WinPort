// ============================================================================
// P.N.03 (GPNE08, Rev.00, Codename MEKA) — Annotated High-Level C++ Reference
// Module: Aegis Suit Selection, Model/Texture Reload & Weapon/Bullet Pipeline
// Sources: 02_KEY_SUBSYS_SLICES.txt (subsys_02_player_weapons.cpp), config.cpp
// ============================================================================
#pragma once
#include <cstdint>

namespace pn03::annotated {

// Aegis Suit Roster (11 Suits in GPNE08, mapped via Global + 0x0004 & + 0x6898)
enum class AegisSuitId : uint8_t {
    PrimaFusion     = 0,  // Default white balanced suit
    PrimaBlazer     = 1,  // Yellow high-offense suit
    PrimaGuardian   = 2,  // Defense-oriented Prima suit
    InteraFusion    = 3,
    InteraBlazer    = 4,
    InteraGuardian  = 5,
    UltimaFusion    = 6,
    UltimaBlazer    = 7,
    UltimaGuardian  = 8,
    Blackbird       = 9,
    Papillon        = 10, // Ultimate unlockable suit
};

// ----------------------------------------------------------------------------
// Suit Swap & Texture Reload Lifecycle (Root Cause of v2.5.0 BUG-05)
// ----------------------------------------------------------------------------
// 1. Player selects a new Aegis Suit in the Intermission / Equipment menu.
// 2. Gameplay parameters (Palm Shot damage, Energy Drive table, Barrier/Shield
//    caps, speed multipliers) update immediately in player work memory and
//    Global (+0x6810..+0x6816, +0x6898).
// 3. Visual model & texture reload:
//    - The suit's compressed texture/palette archive is loaded from DVD
//      (DVDReadPrio / DVDReadAsyncPrio + LzsDecode [0x80077680]) directly into
//      the SAME reusable player-model RAM texture slot (identical data_vaddr,
//      width, height, and GX_TF_CI8 / GX_TF_CMPR format).
//    - For CI8 suits (e.g. Prima Blazer yellow vs Prima Fusion white), both
//      texel indices and/or the 256-entry TLUT palette at tlut.data_vaddr are
//      overwritten in place.
//    - The GameCube engine then invokes GXInvalidateTexAll() [0x80123748]
//      (and/or GXInvalidateTexRegion() [0x8012363C]) to flush the Flipper
//      TMEM texture cache.
// 4. Host Port Requirement (Fixed in v2.5.0 work0002 + work0003):
//    - Keying GPU texture caches solely on (data_vaddr, tlut_vaddr, w, h, fmt)
//      causes Vanessa's visual appearance to stay stuck on the previously
//      equipped suit (e.g., yellow Prima Blazer after switching back to white
//      Prima Fusion).
//    - Both Win32D3D11Host and Win32VulkanHost now key cached textures on
//      GX3DInterface::compute_gc_texture_content_hash() (fast 64-bit FNV-1a
//      over texture bytes + full TLUT palette bytes), backed by an invalidation
//      generation counter incremented on GXInvalidateTexAll/Region and DVDRead.

// ----------------------------------------------------------------------------
// Projectile / Weapon Loop (Verified from blt.obj in subsys_02_player_weapons)
// ----------------------------------------------------------------------------
// - [0x8000AB68] BltMove(void):
//     Iterates active projectile pool (SDA1::nBlt @ -32764(r13), SDA1::BltWork @ -32768(r13)),
//     checks pause bit 0x00040000 in *(u32*)(pG + 0x150), dispatches per-bullet
//     behavior via blt_move_tbl, and returns expired bullets via PushBlt [0x8000AFC4].
// - [0x8000B214] BltEmSearch(BLT_WK*, float): Enemy homing / lock-on acquisition.
// - [0x8000BB2C] BltHitEm(...): Projectile-to-enemy collision & damage dispatch.
// - [0x8000C8C8] BltSet(...): Spawns Palm Shot / Energy Drive projectiles.

} // namespace pn03::annotated
