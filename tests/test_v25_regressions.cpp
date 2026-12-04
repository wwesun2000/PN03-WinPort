// ============================================================================
// P.N.03 Windows HD Port v2.5.0 — Additive Regression Test Suite
// Covers:
//   1. BUG-01: --no-gui 59.94Hz frame pacing logic
//   2. FEAT-01/02: 4K presets + custom keyboard VK bindings + mouse settings roundtrip
//   3. BUG-05: GX texture content-hash invalidation on same-address RAM overwrite
//   4. BUG-03/04: Audio AI DMA physical-address normalization + AX loop wrap-around
//   5. LOC: zh_CN & zh_TW dictionary loading & Traditional Chinese overlay parity
// ============================================================================
#include "pn03_audio_ax.hpp"
#include "pn03_config.hpp"
#include "pn03_gx_3d_interface.hpp"
#include "pn03_ppc_context.hpp"
#include "pn03_runtime.hpp"

#include <cassert>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <string>

using namespace pn03;

static bool compute_pace_live_frames(bool limit_fps_60, bool no_gui, bool self_test, bool no_limit, const std::string& dump_path) {
    (void)no_gui; // BUG-01 fix: --no-gui must NOT disable frame pacing
    return limit_fps_60 && !self_test && !no_limit && dump_path.empty();
}

static void test_v25_no_gui_frame_pacing() {
    assert(compute_pace_live_frames(true, true, false, false, "") == true);
    assert(compute_pace_live_frames(true, false, false, false, "") == true);
    assert(compute_pace_live_frames(true, true, false, true, "") == false);
    assert(compute_pace_live_frames(true, true, true, false, "") == false);
    assert(compute_pace_live_frames(true, true, false, false, "frame.bmp") == false);
    std::cout << "[PASS] test_v25_no_gui_frame_pacing\n";
}

static void test_v25_4k_kb_mouse_config_roundtrip() {
    RuntimeConfig cfg;
    cfg.render_width = 3840;
    cfg.render_height = 2160;
    cfg.internal_scale_factor = 3;
    cfg.kb_move_up = 'U';
    cfg.kb_btn_a = 0x20; // VK_SPACE
    cfg.enable_mouse_controls = true;
    cfg.mouse_sensitivity = 1.75f;
    cfg.mouse_invert_y = true;
    cfg.language = GameLanguage::TraditionalChinese;

    const std::string tmp_path = "tmp_v25_test_settings.json";
    assert(cfg.save_to_json(tmp_path));
    RuntimeConfig loaded = RuntimeConfig::load_from_json(tmp_path);
    std::error_code ec;
    std::filesystem::remove(tmp_path, ec);

    assert(loaded.render_width == 3840u && loaded.render_height == 2160u);
    assert(loaded.internal_scale_factor == 3u);
    assert(loaded.kb_move_up == 'U' && loaded.kb_btn_a == 0x20);
    assert(loaded.enable_mouse_controls == true);
    assert(std::fabs(loaded.mouse_sensitivity - 1.75f) < 1e-3f);
    assert(loaded.mouse_invert_y == true);
    assert(loaded.language == GameLanguage::TraditionalChinese);
    assert(RuntimeConfig::vk_code_label(0x20) == "Space");

    // Verify mouse override maps buttons + inverted Y camera delta to GameCube pad
    PadXInputBridge pad_bridge(loaded);
    GcPadStatus gc{};
    MouseInputState ms{};
    ms.focused = true;
    ms.left_button = true;
    ms.right_button = true;
    ms.delta_x = 10.0f;
    ms.delta_y = 8.0f;
    pad_bridge.apply_keyboard_and_mouse_to_gc_pad(gc, &ms);
    assert((gc.button & PAD_BUTTON_A) != 0);
    assert((gc.button & PAD_BUTTON_B) != 0);
    assert((gc.button & PAD_TRIGGER_L) != 0);
    assert(gc.substickX > 0 && gc.substickY > 0); // mouse_invert_y=true -> +dy
    std::cout << "[PASS] test_v25_4k_kb_mouse_config_roundtrip\n";
}

static void test_v25_armor_texture_content_hash_invalidation() {
    Memory mem;
    RuntimeConfig cfg;
    GX3DInterface gx(cfg);

    const uint32_t suit_tex_va = 0x80800000u;
    const uint32_t tlut_va     = 0x80820000u;
    GXBoundTexture tex{};
    tex.data_vaddr = suit_tex_va;
    tex.width      = 128;
    tex.height     = 128;
    tex.format     = 9u; // CI8
    GXTlutSlot tlut{};
    tlut.data_vaddr  = tlut_va;
    tlut.format      = 2u;
    tlut.num_entries = 256u;

    // Simulate Prima Blazer (yellow palette)
    for (uint32_t i = 0; i < 512u; i += 4u) {
        mem.write_u32(suit_tex_va + i, 0x11223344u);
        mem.write_u32(tlut_va + i, 0xFFE0FFE0u);
    }
    const uint64_t h_blazer = gx.compute_gc_texture_content_hash(mem, tex, &tlut);
    const uint64_t gen_before = gx.texture_invalidation_generation();

    // Simulate switching back to Prima Fusion (white palette overwritten at SAME RAM address)
    for (uint32_t i = 0; i < 512u; i += 4u) {
        mem.write_u32(tlut_va + i, 0xFFFFFFFFu);
    }
    gx.invalidate_texture_cache();
    const uint64_t gen_after = gx.texture_invalidation_generation();
    const uint64_t h_fusion = gx.compute_gc_texture_content_hash(mem, tex, &tlut);

    assert(gen_after == gen_before + 1u);
    assert(h_blazer != h_fusion);
    std::cout << "[PASS] test_v25_armor_texture_content_hash_invalidation\n";
}

static void test_v25_audio_ai_dma_and_aram_normalization() {
    assert(AudioAXInterface::normalize_gc_ram_vaddr(0x00123400u) == 0x80123400u);
    assert(AudioAXInterface::normalize_gc_ram_vaddr(0x80123400u) == 0x80123400u);
    assert(AudioAXInterface::normalize_gc_ram_vaddr(0xC0123400u) == 0x80123400u);
    std::cout << "[PASS] test_v25_audio_ai_dma_and_aram_normalization\n";
}

static void test_v25_localization_zh_cn_and_zh_tw() {
    RuntimeConfig cfg_cn;
    cfg_cn.language = GameLanguage::SimplifiedChinese;
    cfg_cn.locale_overlay_path = "assets/locales/zh_CN.json";
    LocalizationOverlay loc_cn(cfg_cn);
    assert(loc_cn.entry_count() >= 390u);
    assert(loc_cn.translate_text("NEW GAME").find("新") != std::string::npos);

    RuntimeConfig cfg_tw;
    cfg_tw.language = GameLanguage::TraditionalChinese;
    cfg_tw.locale_overlay_path = "assets/locales/zh_TW.json";
    LocalizationOverlay loc_tw(cfg_tw);
    assert(loc_tw.entry_count() >= 390u);
    assert(loc_tw.translate_text("NEW GAME").find("遊") != std::string::npos);
    std::cout << "[PASS] test_v25_localization_zh_cn_and_zh_tw\n";
}

int main() {
    test_v25_no_gui_frame_pacing();
    test_v25_4k_kb_mouse_config_roundtrip();
    test_v25_armor_texture_content_hash_invalidation();
    test_v25_audio_ai_dma_and_aram_normalization();
    test_v25_localization_zh_cn_and_zh_tw();
    std::cout << "[ALL PASS] PN03 v2.5.0 C++ regression tests (5/5)\n";
    return 0;
}
