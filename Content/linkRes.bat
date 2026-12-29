@echo off
setlocal
set "LINK_SCRIPT=%~f0"
powershell.exe -NoProfile -Command "$body = (Get-Content -LiteralPath $env:LINK_SCRIPT -Raw -Encoding UTF8) -split '(?m)^:resources\r?$', 2; & ([scriptblock]::Create($body[1])); exit $LASTEXITCODE"
set "result=%errorlevel%"
if /i not "%~1"=="--no-pause" pause
exit /b %result%

:resources
$root = 'E:\basic_tps_demo_linkRes'
# 每行一个目录名，行首加 # 可停用。含空格的目录名也不用加引号。
$resources = @'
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
Skeleton_Guard
Reaper
Sword_and_shield
ARPG_Warrior
# RocksBoulders
# Foliage_Sets
# OldMines
'@

$content = Split-Path -LiteralPath $env:LINK_SCRIPT
$result = 0
foreach ($line in $resources.Split([char]10)) {
    $name = $line.Trim()
    if (!$name -or $name.StartsWith('#')) { continue }
    try {
        if ($name -in '.', '..' -or $name.IndexOfAny([IO.Path]::GetInvalidFileNameChars()) -ge 0) {
            throw "请只填写目录名：$name"
        }
        $source = Join-Path $root $name
        $link = Join-Path $content $name
        if (!(Test-Path -LiteralPath $source -PathType Container)) {
            throw "缺少资源目录，请放入资源后重新运行：$source"
        }
        $existing = Get-Item -LiteralPath $link -Force -ErrorAction SilentlyContinue
        $backup = $null
        if ($existing) {
            if ($existing.LinkType -in 'Junction', 'SymbolicLink' -and $existing.Target -contains $source) {
                Write-Host "链接已存在：$name"
                continue
            }
            # Windows Git 关闭 core.symlinks 时，将符号链接检出为路径文本。
            if ($existing.PSIsContainer -or ($existing.Attributes -band [IO.FileAttributes]::ReparsePoint) -or
                $existing.Length -gt 4096 -or ![IO.File]::ReadAllText($link).StartsWith('/Volumes/')) {
                throw "已有同名文件、目录或其他链接，未覆盖：$link"
            }
            $entry = git -C $content --literal-pathspecs ls-files --stage -- $name
            if ($LASTEXITCODE -ne 0 -or $entry -notmatch '^120000 ([0-9a-f]+) 0\t') {
                throw "无法确认是 Git 符号链接，未覆盖：$link"
            }
            $expected = $Matches[1]
            $actual = git -C $content hash-object --no-filters -- $name
            if ($LASTEXITCODE -ne 0 -or $actual -ne $expected) {
                throw "文件内容有改动，未覆盖：$link"
            }
            $backup = Join-Path $content ([IO.Path]::GetRandomFileName())
            [IO.File]::Move($link, $backup)
        }
        try {
            New-Item -ItemType Junction -Path $link -Target $source -ErrorAction Stop | Out-Null
        } catch {
            if ($backup) { [IO.File]::Move($backup, $link) }
            throw
        }
        if ($backup) { [IO.File]::Delete($backup) }
        Write-Host "已创建链接：$link -> $source"
    } catch {
        Write-Warning $_.Exception.Message
        $result = 1
    }
}
exit $result
