#!/bin/bash
# 正式编译 basic_tps 编辑器目标（先关闭 UE 编辑器再运行）
set -o pipefail

UE="/Volumes/SSD_UE_Game/soft/EpicGames/UE_5.9"
PROJ="/Volumes/SSD_UE_Game/projects/ue5_basic_tps/basic_tps.uproject"
LOG="$(dirname "$PROJ")/Saved/BuildEditor.log"

mkdir -p "$(dirname "$LOG")" || exit 1

while true; do
    echo "开始编译 basic_tpsEditor（请先关闭 UE 编辑器）……"
    "$UE/Engine/Build/BatchFiles/Mac/Build.sh" basic_tpsEditor Mac Development -Project="$PROJ" -WaitMutex 2>&1 | tee "$LOG"
    status=$?
    echo
    if [[ $status -eq 0 ]]; then
        echo "编译成功（日志：$LOG）"
    else
        echo "编译失败，退出码：$status（日志：$LOG）"
    fi

    while true; do
        IFS= read -r -p "按回车再次编译，输入 q 后回车退出：" answer || exit 0
        case "$answer" in
            "") break ;;
            q|Q) exit 0 ;;
            *) echo "请直接按回车，或输入 q 后回车。" ;;
        esac
    done
done
