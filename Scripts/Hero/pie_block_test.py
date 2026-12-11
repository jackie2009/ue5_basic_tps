# -*- coding: utf-8 -*-
"""PIE 里测被动格挡（先开 PIE；12-11 闪避已删除）。英雄锁血，传送到骷髅附近，临时把格挡几率加到 50%（只这一局）；
统计 N 秒内英雄被打的次数 / 格挡次数 / 左臂格挡动作播放次数。结果 Saved/BlockTest.txt
py ".../pie_block_test.py" [秒数=20]"""
import os, sys, math
import unreal
OUT = os.path.join(unreal.Paths.project_saved_dir(), "BlockTest.txt")
secs = float(sys.argv[1]) if len(sys.argv) > 1 else 20.0
world = unreal.EditorLevelLibrary.get_game_world()
hero = unreal.GameplayStatics.get_player_pawn(world, 0)
lines = []
data = hero.get_editor_property("character_data_comp")
base_block = data.get_attribute(8)
lines.append(f"装备格挡几率 attr8={base_block}  GetBlockChance={hero.get_block_chance():.1f}")
if hero.get_block_chance() < 50:
    data.add_attribute(8, 50)
lines.append(f"测试用格挡几率={hero.get_block_chance():.1f}")

allm = [a for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.MonsterCharacter) if a.get_class().get_name() in ("BP_SkelBlade_C", "BP_SkelGuard_C")]
def crowd(x):
    return sum(1 for o in allm if o != x and unreal.MathLibrary.vector_distance(o.get_actor_location(), x.get_actor_location()) < 1300)
allm.sort(key=crowd)
c = allm[0].get_actor_location()
ps = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.PlayerStart)
home = ps[0].get_actor_location() if ps else hero.get_actor_location()
f = unreal.Vector(home.x - c.x, home.y - c.y, 0.0); fl = max(1.0, math.hypot(f.x, f.y)); f = unreal.Vector(f.x / fl, f.y / fl, 0.0)
want = unreal.Vector(c.x + f.x * 400, c.y + f.y * 400, c.z)
nav = unreal.NavigationSystemV1.project_point_to_navigation(world, want, None, None, unreal.Vector(200, 200, 300))
dst = nav if nav else want
hero.set_actor_location(unreal.Vector(dst.x, dst.y, dst.z + 100), False, True)

st = {"t": 0.0, "hp": data.get_max_hp(), "hits": 0, "arm": 0, "last": "-", "events": []}
data.set_current_hp(data.get_max_hp())

def cur_montages():
    ai = hero.mesh.get_anim_instance()
    m = ai.get_current_active_montage() if ai else None
    return m.get_name() if m else "-"

def tick(dt):
    st["t"] += dt
    try:
        hp = data.get_current_hp()
        if hp < st["hp"]:
            st["hits"] += 1
        data.set_current_hp(data.get_max_hp())
        st["hp"] = data.get_max_hp()
        ai = hero.mesh.get_anim_instance()
        arm = unreal.load_asset("/Game/Combat/Hero/AM_Hero_BlockArm")
        playing = ai.montage_is_playing(arm) if ai else False
        if playing and not st.get("arm_prev"):
            st["arm"] += 1
            st["events"].append(f"{st['t']:.1f}s 格挡动作（当时主动作={cur_montages()}）")
        st["arm_prev"] = playing
    except Exception as e:
        st["events"].append("err " + str(e))
    if st["t"] >= secs:
        unreal.unregister_slate_post_tick_callback(handle)
        lines.append(f"{secs:.0f} 秒：扣血次数={st['hits']}  左臂格挡动作次数={st['arm']}  移速倍率={hero.get_move_speed_scale()}")
        lines.extend(st["events"])
        open(OUT, "w", encoding="utf-8").write("\n".join(lines))

handle = unreal.register_slate_post_tick_callback(tick)
