import unreal, os, shutil, glob
d = unreal.Paths.project_log_dir()
files = sorted(glob.glob(os.path.join(d, "*.log")), key=os.path.getmtime)
out = os.path.join(unreal.Paths.project_saved_dir(), "Map01EditorLog.txt")
if files:
    shutil.copy(files[-1], out)
open(os.path.join(unreal.Paths.project_saved_dir(), "Map01LogPath.txt"), "w").write(d + "\n" + "\n".join(files))
