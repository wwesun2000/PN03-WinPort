# PN03_WinPort Work0010 Report: HELP Menu & 2-Word `0x0006` Control-Code Localization Fix

## 1. Root Cause of Untranslated HELP Menu (`bug_shot2_help_untranslated.jpg`)
- In Capcom P.N.03 UTF-16BE moji message streams, `0x0006` is a **2-word color command** (`0x0006 <color_id>`), `0x000B` is a **2-word indent command** (`0x000B <px>`), and `0x000C`/`0x000F` are **2-word sub-message jump commands**.
- All 8 HELP menu descriptions begin with `0x0000 0x0006 0x0001 <TITLE> 0x0006 0x0000 : <BODY> 0x0001`.
- Previously, `LocalizationOverlay::decode_gc_moji_stream()` and `count_cmes_page_index()` in `src/runtime/localization_zh.cpp` treated the `0x0001` color argument (`color_id = 1`, pink/red) as the `0x0001` end-of-message terminator, truncating every HELP description to `""` and falling back to raw English!

## 2. Fixes in `src/runtime/localization_zh.cpp`
- Updated `decode_gc_moji_stream()` to parse 2-word control codes (`0x0006 <col>`, `0x000B <arg>`, `0x000C`/`0x000F <sub_id>`) and consume the argument word *before* testing `0x0001`, emitting `<col:N>`, `<0b:x>`, and `<sub:xxxx>`.
- Updated `count_cmes_page_index()` with the matching 2-word skip logic so multi-page dialogues containing `0x0006 0x0001` count pages accurately.
- Updated `strip_hex_tags()` and `clean_overlay_display_text()` to support named tags (`<col:N>`, `<0b:17c>` -> `  ▶ `, `<sub:ffff>` -> `%s`) for both normalized dictionary lookup and clean HD CJK overlay rendering.
- *(Note for local `tools/pn03_loc_tool.py`)*: Apply the exact same 2-word advance (`if word in (0x0006, 0x000B, 0x000C, 0x000F): i += 2`) if re-running offline extraction.

## 3. Translation & Validation Summary
- **Total extracted missing strings covered**: **83 / 83** (100% of `01_EXTRACTED_UNTRANSLATED_STRINGS.txt`, covering all 8 HELP descriptions + 9 button sub-chunks, all 16 Energy Drives, all 11 Aegis Suits & Shop prompts, OPTIONS reset prompt, Mission equip prompt, and Core.dat entries, plus 7 HELP/OPTIONS UI labels).
- **`assets/locales/zh_CN.json`**: 490 total keys (+86 added; 3 prior UTF-8 mojibake strings fixed).
- **`assets/locales/zh_TW.json`**: 490 total keys (+86 added; strictly `遊戲`, 0 occurrences of `游戲`, 0 `U+FFFD` replacement characters, stray simplified characters normalized to standard Traditional Chinese).
