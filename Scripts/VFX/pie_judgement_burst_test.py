# -*- coding: utf-8 -*-
"""PIE 里实测裁决律令引爆（营地木桩）：给英雄裁决律令 + 重击，对最近的木桩先打印记再重击，引爆时放慢到 0.2 倍方便截图。
编辑器里执行，不要先开 PIE；约 25 秒后自动停。结果 Saved/JudgementBurstPIE.txt"""
import os, math, time, traceback, unreal
OUT = os.path.join(unreal.Paths.project_saved_dir(), "JudgementBurstPIE.txt")
MARK, HEAVY = 100014, 100004
log = []
st = {"t0": time.time(), "h": None, "gen": None, "wake": 0.0}
def w(*a):
    log.append(" ".join(str(x) for x in a)); open(OUT, "w", encoding="utf-8").write("\n".join(log))

def run():
    world = unreal.EditorLevelLibrary.get_game_world()
    hero = unreal.GameplayStatics.get_player_pawn(world, 0)
    sub = unreal.SkillProgressionSubsystem.get_for_actor(hero)
    data = lambda a: a.get_component_by_class(unreal.CharacterDataComponent)
    sub.reset_progression()
    w("set", sub.debug_set_skill(MARK, 1, 0), sub.debug_set_skill(HEAVY, 1, 0))
    slots = {sub.get_equipped_skill(s): s for s in range(4)}
    w("slots", slots)
    dummies = sorted(unreal.GameplayStatics.get_all_actors_of_class(world, unreal.MonsterCharacter),
                     key=lambda a: a.get_actor_location().distance(hero.get_actor_location()))
    d = dummies[0]
    dl = d.get_actor_location(); hl = hero.get_actor_location()
    v = unreal.Vector(dl.x - hl.x, dl.y - hl.y, 0); n = max(1.0, math.hypot(v.x, v.y))
    yaw = math.degrees(math.atan2(v.y, v.x))
    hero.set_actor_location(unreal.Vector(dl.x - v.x / n * 260, dl.y - v.y / n * 260, hl.z), False, True)
    hero.set_actor_rotation(unreal.Rotator(0, 0, yaw), True)
    hero.get_controller().set_control_rotation(unreal.Rotator(0, -12, yaw))
    # 侧面机位：在英雄和木桩连线的右侧 4 米、高 1.6 米处看木桩
    mid = unreal.Vector((dl.x + hl.x) / 2, (dl.y + hl.y) / 2, dl.z)
    side = unreal.Vector(-v.y / n, v.x / n, 0)
    cam_loc = unreal.Vector(dl.x - v.x / n * 120 + side.x * 420, dl.y - v.y / n * 120 + side.y * 420, dl.z + 110)
    look = unreal.MathLibrary.find_look_at_rotation(cam_loc, unreal.Vector(dl.x, dl.y, dl.z + 40))
    # Python 里不能在 PIE 世界生成摄像机：借最远的那个木桩当机位（藏起来、关碰撞，视角 = 它的眼睛）
    cam = dummies[-1]
    cam.set_actor_enable_collision(False)
    cam.set_actor_hidden_in_game(True)
    cam.set_actor_location(unreal.Vector(cam_loc.x, cam_loc.y, cam_loc.z - 60), False, True)
    cam.set_actor_rotation(unreal.Rotator(0, 0, look.yaw), True)
    yield 1.0
    hero.get_controller().set_view_target_with_blend(cam, 0.0)
    hero.set_current_rage(3.0)
    w("mark", hero.use_skill_slot(slots[MARK], 1, None))
    yield 1.5
    hp = data(d).get_current_hp()
    w("heavy", hero.use_skill_slot(slots[HEAVY], 1, None), "dummyHP", hp)
    for _ in range(40):
        yield 0.05
        if data(d).get_current_hp() < hp:
            break
    unreal.GameplayStatics.set_global_time_dilation(world, 0.15)
    w("hit -> slow motion")
    yield 0.3
    for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor):
        if "Judgement" in a.get_class().get_name():
            al = a.get_actor_location(); dl2 = d.get_actor_location()
            w("  effect", a.get_class().get_name(), "loc", [round(al.x - dl2.x), round(al.y - dl2.y), round(al.z - dl2.z)], "rot", a.get_actor_rotation())
            for c in a.get_components_by_class(unreal.SceneComponent):
                cl = c.get_world_location()
                w("     comp", c.get_name(), [round(cl.x - dl2.x), round(cl.y - dl2.y), round(cl.z - dl2.z)])
    yield 8.0
    unreal.GameplayStatics.set_global_time_dilation(world, 1.0)
    w("end")

def tick(dt):
    try:
        now = time.time()
        world = unreal.EditorLevelLibrary.get_game_world()
        if world is None or now - st["t0"] < 5.0:
            if now - st["t0"] > 40: finish()
            return
        if st["gen"] is None: st["gen"] = run()
        if now < st["wake"]: return
        try: st["wake"] = now + next(st["gen"])
        except StopIteration: finish()
    except Exception:
        w(traceback.format_exc()); finish()

def finish():
    if st["h"] is not None:
        unreal.unregister_slate_post_tick_callback(st["h"]); st["h"] = None
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_end_play()

unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
st["h"] = unreal.register_slate_post_tick_callback(tick)
