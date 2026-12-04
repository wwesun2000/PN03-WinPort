# PN03_WinPort v2.5.0 — Localization Audit & Regression Test Report (`work0004`)

## 1. `zh_CN.json` Audit Summary
- Audited all **401** translation entries against `assets/locales/zh_CN_translation_sheet.csv` (the 5 unmapped CSV rows `TDTD`, `EDED`, `EDE0`, `EDDT`, `DDTD` are raw engine control tokens intentionally excluded from text overlay dictionaries).
- Verified **0 control-tag mismatches** (`<06>`, `<08>`, `<0e>`, `<36>`, `<ffff>`, etc.) across all 401 entries.
- Polished terminology:
  - `KASHA SUIT`: `"火车间谍型装甲 (Kasha)"` -> `"火车型机动装甲 (Kasha)"` (correcting literal mistranslation of Japanese mythological *Kasha*).

## 2. New Traditional Chinese Dictionary (`assets/locales/zh_TW.json`)
- Created complete **401-entry** Traditional Chinese dictionary with `"locale": "zh_TW"`, 100% key and control-tag parity, and authentic Taiwan/HK gaming terminology:

| English Term | `zh_CN` | `zh_TW` |
| :--- | :--- | :--- |
| `AEGIS SUIT` | 神盾标准型装甲 (Aegis Suit) | 神盾標準型裝甲 (Aegis Suit) |
| `KASHA SUIT` | 火车型机动装甲 (Kasha) | 火車型機動裝甲 (Kasha) |
| `PAPILLON SUIT` | 蝶翼终极型装甲 (Papillon) | 蝶翼終極型裝甲 (Papillon) |
| `ENERGY DRIVE` | 能量必杀驱动 (Energy Drive) | 能量必殺驅動 (Energy Drive) |
| `LOAD GAME` | 读取存档 (LOAD GAME) | 讀取存檔 (LOAD GAME) |
| `EXIT GAME` | 退出游戏 | 結束遊戲 |
| `Memory Card` | 记忆卡 | 記憶卡 |
| `Controller` | 手柄 | 手把 |
| `Settings / Info` | 设置 / 信息 | 設定 / 資訊 |

## 3. `src/runtime/localization_zh.cpp` Multi-CJK Support
- Added `is_cjk_overlay_language(GameLanguage)` covering both `GameLanguage::SimplifiedChinese` (`6`) and `GameLanguage::TraditionalChinese` (`7`, added in `result0001`'s `include/pn03_config.hpp`).
- Auto-resolves `assets/locales/zh_TW.json` and `assets/locales/zh_TW/iso_override/` when `TraditionalChinese` is active while retaining full CJK kinsoku wrapping.

## 4. v2.5.0 Regression Tests Added
- `tests/test_v25_regressions.cpp`: 5 additive C++20 regression tests covering `--no-gui` pacing, 4K + KB/Mouse config roundtrip, armor texture content-hash invalidation, AI DMA/ARAM physical-address normalization, and `zh_CN`/`zh_TW` loading.
- `tests/test_v25_loc_and_config.py`: Automated Python verifier executed in sandbox (PASS).
