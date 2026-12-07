# PIE：记录移动中小怪的脚相对身体的摆动（判断是走路还是滑行），8 秒后写 Saved/FootProbe.txt
import unreal, os, math
world = unreal.EditorLevelLibrary.get_game_world()
mobs = [a for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.MonsterCharacter) if a.get_class().get_name().startswith("BP_Skel")]
data = {m.get_name()[-6:]: [] for m in mobs}
st = {"t": 0.0}
def tick(dt):
    st["t"] += dt
    for m in mobs:
        if not unreal.SystemLibrary.is_valid(m): continue
        v = m.get_velocity(); spd = math.hypot(v.x, v.y)
        f = m.mesh.get_socket_location("foot_l"); a = m.get_actor_location()
        fwd = m.get_actor_forward_vector(); rgt = m.get_actor_right_vector()
        d = f - a
        ai = m.mesh.get_anim_instance()
        data[m.get_name()[-6:]].append((spd, d.x*fwd.x + d.y*fwd.y, d.x*rgt.x + d.y*rgt.y, ai.get_editor_property("speed") if ai else -1))
    if st["t"] > 8:
        unreal.unregister_slate_post_tick_callback(h)
        out = []
        for k, rows in data.items():
            mv = [r for r in rows if r[0] > 60]
            if not mv:
                out.append(f"{k}: 没怎么移动 ({len(rows)} 帧)"); continue
            fx = [r[1] for r in mv]; fy = [r[2] for r in mv]
            out.append(f"{k}: 移动帧 {len(mv)} 平均速度 {sum(r[0] for r in mv)/len(mv):.0f} animSpeed {sum(r[3] for r in mv)/len(mv):.0f} 脚前后摆动 {min(fx):.0f}~{max(fx):.0f} 左右 {min(fy):.0f}~{max(fy):.0f}")
        open(os.path.join(unreal.Paths.project_saved_dir(), "FootProbe.txt"), "w", encoding="utf-8").write("\n".join(out))
h = unreal.register_slate_post_tick_callback(tick)
