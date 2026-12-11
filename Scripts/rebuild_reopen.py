# -*- coding: utf-8 -*-
"""保存所有改动 → 后台“等编辑器退出 → 编译 → 成功就重新打开工程” → 退出编辑器。日志 Saved/BuildEditor.log"""
import subprocess
import unreal
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
subprocess.Popen(['/bin/bash', '/Volumes/SSD_UE_Game/projects/ue5_basic_tps/Tools/build_editor_bg.sh', '--reopen'], start_new_session=True)
unreal.SystemLibrary.quit_editor()
