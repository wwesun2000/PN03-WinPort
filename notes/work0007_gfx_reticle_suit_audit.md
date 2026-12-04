# PN03_WinPort Work0007 Audit: Rainbow Corridor EFB Copy, Vulkan Lock-On Reticle & Suit Swap Cache

## 1. Rainbow Corridor Texture (`bug_shot1_rainbow_corridor_tex.jpg`)
- **Root Cause**: `GXSetTexCopySrc` (`0x80120FDC`), `GXSetTexCopyDst` (`0x801210A8`), and `GXCopyTex` (`0x80121A7C`) were unimplemented no-ops in `src/runtime/gx_3d_interface.cpp`. When P.N.03 performs an EFB-to-texture copy for corridor barriers/distortion quads, the destination RAM buffer remains uninitialized memory, causing `decode_gc_texture_to_rgba8` to render rainbow mosaic noise.
- **Fix (Entry-Point-Only HLE)**:
  - Recorded `tex_copy_src_[4]`, `tex_copy_dst_[2]`, `tex_copy_fmt_`, and `tex_copy_mipmap_` in `GX3DInterface`.
  - Implemented `GXSetTexCopySrc` (`0x80120FDC`), `GXSetTexCopyDst` (`0x801210A8`), and `GXCopyTex` (`0x80121A7C`).
  - Normalized `GX_CTF_*` copy formats to base `GX_TF_*` storage layouts, wrote clean deterministic zeroed bytes for alpha-capable/CMPR formats and EFB clear color for opaque `GX_TF_RGB565`, and called `invalidate_texture_cache()`.

## 2. Missing Enemy Lock-On Reticle under Vulkan 1.3 (and D3D11 parity notes)
- **Root Causes Identified**:
  1. **TEV Register Index Mismatch**: In Dolphin GX, `GX_TEVPREV = 0`, `GX_TEVREG0 (C0) = 1`, `GX_TEVREG1 (C1) = 2`, `GX_TEVREG2 (C2) = 3`. `GXSetTevColor` (`0x80124B9C`) wrote `GX_TEVREG0` to `tev_colors_[1]` without marking `batch_state_dirty_ = true`, and `emit_draw_batch` always copied `tev_colors_[0]` instead of the register referenced by stage 0 (`C0`/`C1`/`C2`/`KONST`).
  2. **Vulkan Pure Additive Blend (`GX_BL_ONE, GX_BL_ONE`)**: `win32_vulkan_host.cpp` only had 3 blend pipelines (`opaque`, `SRC_ALPHA / INV_SRC_ALPHA`, `SRC_ALPHA / ONE`). Additive HUD/ESP reticles using `GX_BL_ONE, GX_BL_ONE` with `alpha = 0` multiplied source RGB by `0.0`, rendering completely invisible!
  3. **Widescreen Ortho Frustum Clipping**: In `win32_vulkan_host.cpp`, widening the scissor rect alone cannot unclip 2D ortho reticles whose projected X lies outside the 4:3 `[src_x, src_x + src_w]` range because Vulkan clips vertices against NDC `[-1, +1]` before viewport transform.
  4. **`GX_POINTS` Support**: Added billboard quad expansion for `GX_POINTS` (`0xB8`) alongside `GX_LINES`/`GX_LINESTRIP`.
- **Fixes Applied**:
  - Updated `emit_draw_batch`, `GXSetTevColor`, `GXSetTevColorS10`, `GXSetTevKColor`, and `GXSetTevColorIn` in `src/runtime/gx_3d_interface.cpp` to resolve `C0`/`C1`/`C2`/`KONST` accurately.
  - Expanded `gx_pipelines[3][3][4]` in `src/runtime/win32_vulkan_host.cpp` to add `blend_idx = 3` (`VK_BLEND_FACTOR_ONE`, `VK_BLEND_FACTOR_ONE`).
  - Added widescreen ortho projection widening when an ortho batch contains vertices outside `[src_x, src_x + src_w]`.
- **Matching D3D11 Parity Note (`src/runtime/win32_d3d11_host.cpp`)**:
  - Mirror `blend_idx = 3` (`D3D11_BLEND_ONE`, `D3D11_BLEND_ONE`) for `batch.blend_type == 1u && batch.blend_src == 1u && batch.blend_dst == 1u`, and mirror the widescreen ortho X expansion + `tlut.snapshot_hash` dedup key in `win32_d3d11_host.cpp`.

## 3. Suit Swap Appearance Failure (`cShopCtrl::subShopLoadSuit` @ `0x800C45D0`)
- **PPC Root Cause**: `cShopCtrl::subShopLoadSuit` (`0x800C45D0`) loads every newly selected Aegis suit from ARAM via `cAram2Mem::LoadData` (`0x800D0C38`) into the **same fixed RAM buffer address** (`r28 = *(r29 + 148)`) and rebinds textures via `cIdMain::SetTexPrim` (`0x8007245C`).
- **Graphics Cache Root Causes**:
  1. `GXLoadTlut` (`0x8012327C`) stored only a RAM pointer (`data_vaddr`) instead of snapshotting palette entries into `GXTlutSlot` (real GC copies into TMEM).
  2. `GXInitTexObj` (`0x8012270C`), `GXInitTexObjCI` (`0x80122980`), and `GXInitTexObjData` (`0x80122B5C`) did not call `invalidate_texture_cache()`.
  3. `win32_vulkan_host.cpp`'s per-frame `frame_tex_view_dedup` key did not include the TLUT content hash (`tlut.snapshot_hash`).
- **Fixes Applied**:
  - Snapshotted up to 256 `uint16_t` palette entries + FNV-1a `snapshot_hash` into `GXTlutSlot` at `GXLoadTlut` time.
  - Updated `decode_tlut_entry`, `compute_gc_texture_content_hash` (also bumped full-hash threshold to 4096 bytes & 128 probes), `same_tlut`, and Vulkan `addr_key` to use `snapshot_hash`.
  - Added `invalidate_texture_cache()` to `GXInitTexObj`, `GXInitTexObjCI`, and `GXInitTexObjData`.
  - *(Companion fix in `work0009`)*: Also call `gx.invalidate_texture_cache()` on ARAM->MRAM DMA in `ARStartDMA` (`dolphin_sdk_hle.cpp`).
