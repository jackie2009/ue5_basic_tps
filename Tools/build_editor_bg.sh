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
    # 直接启动编辑器可执行文件（open .uproject 从编辑器子进程里调用会失败）。
    # 用 env -i 清掉从旧编辑器继承来的环境变量：12-10 不清时新编辑器能起来，但 MCP 服务（8000 端口）没启动；
    # 从终端双击 RebuildAndOpen.command 启动的则正常。
    nohup env -i HOME="$HOME" USER="$USER" LOGNAME="$LOGNAME" TMPDIR="$TMPDIR" LANG="${LANG:-zh_CN.UTF-8}" \
        PATH="/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin" \
        "$UE/Engine/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor" "$PROJ" >/dev/null 2>&1 &
    disown
fi
