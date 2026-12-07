import unreal, os, traceback
out=[]
try:
    w = unreal.EditorLevelLibrary.get_game_world()
    out.append(f"game world {w.get_name() if w else None}")
    if w:
        pc = unreal.GameplayStatics.get_player_controller(w, 0)
        pawn = unreal.GameplayStatics.get_player_pawn(w, 0)
        out.append(f"pc={pc.get_class().get_name() if pc else None} pawn={pawn.get_class().get_name() if pawn else None}")
        heroes = unreal.GameplayStatics.get_all_actors_of_class(w, unreal.HeroCharacter)
        out.append(f"heroes={[h.get_name() for h in heroes]}")
        gm = unreal.GameplayStatics.get_game_mode(w)
        out.append(f"gm={gm.get_class().get_name() if gm else None} paused={unreal.GameplayStatics.is_game_paused(w)}")
except Exception:
    out.append(traceback.format_exc())
open(os.path.join(unreal.Paths.project_saved_dir(), "PieState.txt"), "w").write("\n".join(out))
