# -*- coding: utf-8 -*-
"""PIE 里在英雄面前循环播放几个 Niagara 特效，方便截图对比（编辑器里执行，不要先开 PIE；20 秒后自动停）。
要看的特效改 SYSTEMS。结果 Saved/VfxPreview.txt"""
import os, time, traceback, unreal
# (特效, 缩放, 离英雄脚下的高度, 左右偏移) —— 同一组的偏移相同就叠在一起
SYSTEMS = [
    ("/Game/ARPGVFXPack02/NS/Impack/NS_Impack", 1.6, 110, 260),
    ("/Game/ARPGVFXPack02/NS/Impack/NS_Impack", 1.0, 110, -260),
]
DURATION = 20.0
INTERVAL = 1.6
OUT = os.path.join(unreal.Paths.project_saved_dir(), "VfxPreview.txt")
st = {"t0": time.time(), "h": None, "next": 0.0, "systems": None}
log = []
def tick(dt):
    try:
        world = unreal.EditorLevelLibrary.get_game_world()
        now = time.time()
        if world is None or now - st["t0"] < 5.0:
            return
        hero = unreal.GameplayStatics.get_player_pawn(world, 0)
        if st["systems"] is None:
            st["systems"] = [(unreal.load_asset(p), sc, z, off) for p, sc, z, off in SYSTEMS]
            log.append("loaded %s" % [s[0].get_name() if s[0] else None for s in st["systems"]])
        if now >= st["next"]:
            st["next"] = now + INTERVAL
            loc = hero.get_actor_location(); fwd = hero.get_actor_forward_vector(); right = hero.get_actor_right_vector()
            foot = loc.z - 90  # 胶囊体中心到脚底
            for s, sc, z, off in st["systems"]:
                p = unreal.Vector(loc.x + fwd.x * 520 + right.x * off, loc.y + fwd.y * 520 + right.y * off, foot + z)
                unreal.NiagaraFunctionLibrary.spawn_system_at_location(world, s, p, unreal.Rotator(0, 0, 0), unreal.Vector(sc, sc, sc), True)
        if now - st["t0"] > DURATION + 5.0:
            unreal.unregister_slate_post_tick_callback(st["h"])
            unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_end_play()
            log.append("done")
    except Exception:
        log.append(traceback.format_exc())
        unreal.unregister_slate_post_tick_callback(st["h"])
    open(OUT, "w", encoding="utf-8").write("\n".join(log))
unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
st["h"] = unreal.register_slate_post_tick_callback(tick)
