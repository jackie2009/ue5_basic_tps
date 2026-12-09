# -*- coding: utf-8 -*-
"""PIE 里用：检查骷髅是否还会“蹦跳后撤”、是否站桩。英雄传送到某类怪前方，统计 N 秒。
   py ".../pie_hop_probe.py" [blade|guard|mage|boss] [秒数=10] [距离=700]  -> Saved/HopProbe.txt"""
import os, sys, math
import unreal

OUT = os.path.join(unreal.Paths.project_saved_dir(), "HopProbe.txt")
which = sys.argv[1] if len(sys.argv) > 1 else "blade"
secs = float(sys.argv[2]) if len(sys.argv) > 2 else 10.0
dist = float(sys.argv[3]) if len(sys.argv) > 3 else 700.0
KIND = {"BP_SkelBlade_C": "blade", "BP_SkelGuard_C": "guard", "BP_SkelFrostMage_C": "mage", "BP_SkeletonKing_C": "boss"}

world = unreal.EditorLevelLibrary.get_game_world()
hero = unreal.GameplayStatics.get_player_pawn(world, 0)
lines, mobs = [], []
allm = [a for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.MonsterCharacter) if a.get_class().get_name() in KIND]
cands = [a for a in allm if KIND[a.get_class().get_name()] == which]
def crowd(x):
    return sum(1 for o in allm if o != x and unreal.MathLibrary.vector_distance(o.get_actor_location(), x.get_actor_location()) < 1300)
cands.sort(key=crowd)
center = cands[0] if cands else None
if hero and center:
    c = center.get_actor_location()
    ps = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.PlayerStart)
    home = ps[0].get_actor_location() if ps else hero.get_actor_location()
    f = unreal.Vector(home.x - c.x, home.y - c.y, 0.0); fl = max(1.0, math.hypot(f.x, f.y)); f = unreal.Vector(f.x / fl, f.y / fl, 0.0)
    want = unreal.Vector(c.x + f.x * dist, c.y + f.y * dist, c.z)
    nav = unreal.NavigationSystemV1.project_point_to_navigation(world, want, None, None, unreal.Vector(200, 200, 300))
    dst = nav if nav else want
    hero.set_actor_location(unreal.Vector(dst.x, dst.y, dst.z + 100), False, True)
    for a in allm:
        if unreal.MathLibrary.vector_distance(a.get_actor_location(), c) < 1600:
            mobs.append(a)
lines.append(f"{which}: tracking {[m.get_name() for m in mobs]}")
st = {m.get_name(): dict(kind=KIND[m.get_class().get_name()], back=0.0, backmax=0.0, backfast=0.0, side=0.0, sidemax=0.0, sidefast=0.0, fwd=0.0, idle=0.0, atk=0.0, dodges=0, last="-", montages=set(), idle_since=-1.0, idle_info="", episodes=[]) for m in mobs}
T = {"t": 0.0}

def mname(c):
    try:
        ai = c.mesh.get_anim_instance(); m = ai.get_current_active_montage() if ai else None
        return m.get_name() if m else "-"
    except Exception:
        return "err"

hdata = hero.get_editor_property("character_data_comp") if hero else None

def tick(dt):
    T["t"] += dt
    try:
        if hdata:  # 英雄锁血，避免被打死干扰统计
            hdata.set_current_hp(hdata.get_max_hp())
        hl = hero.get_actor_location()
        for m in mobs:
            if not unreal.SystemLibrary.is_valid(m):
                continue
            s = st[m.get_name()]
            mn = mname(m)
            if mn != s["last"] and mn != "-":
                s["montages"].add(mn)
                if "Dodge" in mn or "dodge" in mn:
                    s["dodges"] += 1
            s["last"] = mn
            l = m.get_actor_location()
            if math.hypot(l.x - hl.x, l.y - hl.y) > 1400:
                continue
            v = m.get_velocity(); sp = math.hypot(v.x, v.y)
            fw = m.get_actor_forward_vector()
            if mn != "-":
                s["atk"] += dt
            idle_now = sp < 15 and mn == "-"
            if idle_now and s["idle_since"] < 0:
                to = unreal.MathLibrary.find_look_at_rotation(l, hl).yaw
                face = (m.get_actor_rotation().yaw - to + 540) % 360 - 180
                s["idle_since"] = T["t"]; s["idle_info"] = f"d={math.hypot(l.x - hl.x, l.y - hl.y):.0f} face={face:.0f}"
            elif not idle_now and s["idle_since"] >= 0:
                dur = T["t"] - s["idle_since"]
                if dur > 0.2:
                    s["episodes"].append(f"{s['idle_since']:.1f}s+{dur:.2f}({s['idle_info']}->{mn})")
                s["idle_since"] = -1.0
            if sp < 15:
                if mn == "-":
                    s["idle"] += dt
                continue
            dot = (v.x * fw.x + v.y * fw.y) / sp
            if dot < -0.4:
                s["back"] += dt; s["backmax"] = max(s["backmax"], sp)
                if sp > 95:
                    s["backfast"] += dt
            elif dot < 0.5:
                s["side"] += dt; s["sidemax"] = max(s["sidemax"], sp)
                if sp > 90:
                    s["sidefast"] += dt
            else:
                s["fwd"] += dt
    except Exception as e:
        lines.append("err " + str(e))
    if T["t"] >= secs:
        unreal.unregister_slate_post_tick_callback(handle)
        for n, s in st.items():
            lines.append(f"{n} [{s['kind']}] 前进{s['fwd']:.1f}s 横移{s['side']:.1f}s(最快{s['sidemax']:.0f}, 超90的{s['sidefast']:.2f}s) 后退{s['back']:.1f}s(最快{s['backmax']:.0f}, 超95的{s['backfast']:.2f}s) 站着不动{s['idle']:.1f}s 动作中{s['atk']:.1f}s 闪避{s['dodges']}次 动作={sorted(s['montages'])}")
            lines.append("   站立片段: " + " ".join(s["episodes"]))
        lines.append(f"hero hp alive={unreal.SystemLibrary.is_valid(hero)}")
        open(OUT, "w", encoding="utf-8").write("\n".join(lines))

handle = unreal.register_slate_post_tick_callback(tick)
