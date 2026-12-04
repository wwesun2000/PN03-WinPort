#!/usr/bin/env python3
"""PN03_WinPort v2.5.0 Localization & Config Guardrail Verifier."""
import json
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
TAG_RE = re.compile(r"<[0-9a-fA-F]{2,4}>")
# Simplified-only characters that should NEVER appear in zh_TW.json
FORBIDDEN_SIMPLIFIED = set("万与专业个丰为么乐习书买亲们价众优会传伤体佣侦储兑关兴军冲决净准凤凭击刚创务动励势区单卫历压发变号吗听启围圆场坏声处备够头奖奥实对将层帮广应废开异弹强当征忆态总悬惯戏战扩扫护报择换据摆撑敌数断无时晓暂术机杀杂极枢枪标样档检欢毁气汇没测满潜灭灯点炼烦状猎环现电画盖确碍礼离种笔签简类红级纯纹练终经结绕给统继续综绿编联胜脉脏脸苍装见觉触计让讯记许设评识诉试话该详说请诺读谁调谈谍谢败账贫购贯资赌赏赚车转轮轰轻载较辅输达过运还这进远连选遗鉴钟铁锁错键镜长门闪闭问闲间阳阵阶际随隐难顶项顺须预领颈频题额饭馈马驱验鱼鲜鸟鸥鸦鹅鹞鹫鹰")

def main() -> int:
    zh_cn_path = ROOT / "assets/locales/zh_CN.json"
    zh_tw_path = ROOT / "assets/locales/zh_TW.json"
    cfg_path   = ROOT / "config/pn03_settings.json"

    zh_cn = json.loads(zh_cn_path.read_text(encoding="utf-8"))
    zh_tw = json.loads(zh_tw_path.read_text(encoding="utf-8"))
    assert zh_cn["locale"] == "zh_CN", f"Unexpected zh_CN locale: {zh_cn['locale']}"
    assert zh_tw["locale"] == "zh_TW", f"Unexpected zh_TW locale: {zh_tw['locale']}"
    assert zh_cn["game_id"] == "GPNE08" and zh_tw["game_id"] == "GPNE08"

    cn_keys = set(zh_cn.keys())
    tw_keys = set(zh_tw.keys())
    assert cn_keys == tw_keys, f"Key mismatch: {len(cn_keys ^ tw_keys)} diffs"

    meta = {"locale", "game_id", "font_atlas"}
    stray_simp = []
    for k in sorted(cn_keys - meta):
        v_cn = zh_cn[k]
        v_tw = zh_tw[k]
        assert isinstance(v_cn, str) and len(v_cn.strip()) > 0, f"Empty zh_CN value for {k!r}"
        assert isinstance(v_tw, str) and len(v_tw.strip()) > 0, f"Empty zh_TW value for {k!r}"
        k_tags = TAG_RE.findall(k)
        assert TAG_RE.findall(v_cn) == k_tags, f"zh_CN tag mismatch on {k!r}"
        assert TAG_RE.findall(v_tw) == k_tags, f"zh_TW tag mismatch on {k!r}"
        bad = [ch for ch in v_tw if ch in FORBIDDEN_SIMPLIFIED]
        if bad:
            stray_simp.append((k, bad))

    assert not stray_simp, f"Stray Simplified chars in zh_TW.json: {stray_simp[:10]}"
    assert zh_cn["KASHA SUIT"] == "火车型机动装甲 (Kasha)"
    assert zh_tw["KASHA SUIT"] == "火車型機動裝甲 (Kasha)"

    if cfg_path.exists():
        cfg = json.loads(cfg_path.read_text(encoding="utf-8"))
        assert cfg.get("iso_path", None) == "", "iso_path must be empty string for compliance"
        for ck in ("cheat_god_mode", "cheat_infinite_energy", "cheat_infinite_credits", "cheat_unlock_all_suits"):
            assert cfg.get(ck) is False, f"{ck} must be false by default"
        for kbk in ("kb_move_up", "kb_btn_a", "enable_mouse_controls", "mouse_sensitivity", "mouse_invert_y"):
            assert kbk in cfg, f"Missing v2.5.0 key {kbk} in pn03_settings.json"

    print(f"[PASS] test_v25_loc_and_config: {len(cn_keys - meta)} entries verified in zh_CN.json & zh_TW.json (0 tag mismatches, 0 stray simplified chars, config guardrails OK)")
    return 0

if __name__ == "__main__":
    sys.exit(main())
