#!/bin/bash
# AI 用：后台编译 basic_tpsEditor（不交互）。日志 Saved/BuildEditor.log，结束后写 Saved/BuildEditor.done（内容 = 退出码）。
# 参数 --reopen：等编辑器退出后再编译，成功就重新打开工程。
UE="/Volumes/SSD_UE_Game/soft/EpicGames/UE_5.9"
PROJ="/Volumes/SSD_UE_Game/projects/ue5_basic_tps/basic_tps.uproject"
SAVED="$(dirname "$PROJ")/Saved"
LOG="$SAVED/BuildEditor.log"
DONE="$SAVED/BuildEditor.done"
mkdir -p "$SAVED"
rm -f "$DONE"
if [[ "$1" == "--reopen" ]]; then
    while pgrep -x UnrealEditor >/dev/null; do sleep 2; done
fi
"$UE/Engine/Build/BatchFiles/Mac/Build.sh" basic_tpsEditor Mac Development -Project="$PROJ" -WaitMutex > "$LOG" 2>&1
status=$?
echo "$status" > "$DONE"
if [[ "$1" == "--reopen" && $status -eq 0 ]]; then
    # 直接启动编辑器可执行文件（open .uproject 依赖文件关联，从编辑器子进程里调用时会失败）
    nohup "$UE/Engine/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor" "$PROJ" >/dev/null 2>&1 &
    disown
fi
