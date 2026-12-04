# PN03_WinPort v2.5.0 — work0002 Graphics Analysis & Fixes

## 1. BUG-02: Large Area / Crowded Enemies Framerate Drops (WineD3D & iGPU)
- **Root Causes**:
  1. `GX3DInterface::emit_draw_batch()` split draw calls whenever any `GXSet*` call dirtied `batch_state_dirty_`, even when the resolved state matched the previous draw batch.
  2. `Win32D3D11Host` allocated `scene_cb_` as `D3D11_USAGE_DEFAULT` and called `ID3D11DeviceContext::UpdateSubresource()` inside the per-draw loop, causing synchronous `glBufferSubData` stalls under WineD3D/Proton.
  3. `Win32VulkanHost` unconditionally called `vkCmdBindDescriptorSets()` on every draw call even when descriptor set and dynamic UBO offset were unchanged.
- **Fixes**:
  - Added full resolved-state comparison & draw-call coalescing in `GX3DInterface::emit_draw_batch()`.
  - Switched D3D11 `scene_cb_` to `D3D11_USAGE_DYNAMIC` + `D3D11_CPU_ACCESS_WRITE` with `Map(D3D11_MAP_WRITE_DISCARD)` / `Unmap`.
  - Added per-frame texture lookup deduplication (`frame_tex_srv_dedup_` / `frame_tex_view_dedup`) in both D3D11 and Vulkan, plus descriptor-set/UBO-offset dirty tracking in Vulkan.

## 2. BUG-05: Armor / Suit Visual Appearance Stuck After Switching Suits
- **Root Cause**:
  1. `GXInvalidateTexRegion` (`0x8012363C`) and `GXInvalidateTexAll` (`0x80123748`) in `src/runtime/gx_3d_interface.cpp` were no-ops.
  2. Both D3D11 and Vulkan keyed cached textures strictly on `(data_vaddr, tlut.data_vaddr, width, height, format)`. When switching from Prima Blazer back to Prima Fusion, GameCube overwrites the same RAM buffer and calls `GXInvalidateTexAll`, but both backends returned the stale cached Prima Blazer texture.
- **Fixes**:
  - Added `tex_invalidation_gen_` atomic generation counter and `invalidate_texture_cache()` to `GX3DInterface`, wired to `GXInvalidateTexRegion` (`0x8012363C`) and `GXInvalidateTexAll` (`0x80123748`).
  - Implemented `GX3DInterface::compute_gc_texture_content_hash()` using fast 64-bit FNV-1a (exact hash for <= 1 KB, 64 evenly-spaced 8-byte probes across the full source buffer for larger textures, plus full TLUT palette hashing for CI4/CI8/CI14X2).
  - Updated both D3D11 and Vulkan texture caches to key on `compute_gc_texture_content_hash()` with O(1) per-frame address deduplication cleared each frame and whenever `tex_invalidation_gen_` increments.
- **Companion One-Line Hook Note (`src/runtime/dolphin_sdk_hle.cpp`, also included in `result0003`)**:
  Call `global_gx_3d_interface().invalidate_texture_cache();` on `DVDRead*` completion and `DCFlushRange` (`0x800ED520` / `0x800ED578`).

## 3. BUG-07: Green Target Lock-On Indicators Missing in Widescreen Under Vulkan
- **Root Causes**:
  1. `GX3DInterface::append_primitive_indices()` emitted degenerate zero-area triangles `(i, i+1, i+1)` for `GX_LINES` / `GX_LINESTRIP`, producing zero pixels.
  2. `Win32VulkanHost` capped dynamic GX UBOs at `kMaxGxUboSlotsPerFrame = 8192`, causing trailing HUD/lock-on batches in busy rooms to reuse stale projection matrices.
  3. World-projected green lock-on target reticles drawn in widescreen ortho mode could be constrained to 4:3 pillarbox bounds or collapsed by Vulkan's strict scissor rect clamping.
- **Fixes**:
  - Expanded `GX_LINES` (pairs) and `GX_LINESTRIP` (connected segments) in `gx_3d_interface.cpp` into visible 2-triangle screen-space ribbon quads.
  - Raised `kMaxGxUboSlotsPerFrame` to `16384u` in `win32_vulkan_host.cpp`.
  - Enabled full-EFB widescreen bounds and non-collapsing scissor guard for green/blended ortho lock-on target indicators in `win32_vulkan_host.cpp`.
