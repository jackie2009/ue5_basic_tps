#!/bin/bash
cd "$(dirname "$0")" || exit 1
root="/Volumes/SSD_UE_Game/ue5_basic_tps_linkRes"
resources=(
    Old_Rome
    Roman_and_Celtic_pack
    Thornfall
    MedievalProps_V02_Meshingun
    NordicVillage
    FoliagePack_Meshingun
    NPC_Characters_Pack
    RocksBoulders2
    TwistedTrees
    AnchientRuins
    # Foliage_Sets
    # OldMines
)

result=0
for name in "${resources[@]}"; do
    source_dir="$root/$name"
    if [[ ! -d "$source_dir" ]]; then
        echo "缺少资源目录，请放入资源后重新运行：$source_dir"
        result=1
    elif [[ -L "$name" && "$name" -ef "$source_dir" ]]; then
        echo "链接已存在：$name"
    elif [[ -e "$name" || -L "$name" ]]; then
        echo "已有同名文件、目录或其他链接，未覆盖：$PWD/$name"
        result=1
    elif ln -s "$source_dir" "$name"; then
        echo "已创建链接：$PWD/$name -> $source_dir"
    else
        result=1
    fi
done

if [[ -t 0 ]]; then
    read -r -p "按回车键退出…"
fi
exit "$result"
