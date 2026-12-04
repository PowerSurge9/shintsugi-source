# Builds the Epic-only version.dll (Shatterline EGS mod) with the portable llvm-mingw toolchain in ..\tools
#   (default)  out\version.dll;  -Install copies it into the Epic game's Bin
param([switch]$Install)
$ErrorActionPreference = 'Stop'
$here = $PSScriptRoot
$tools = "$here\..\tools\llvm-mingw"
if (-not (Test-Path $tools)) {
    # a git worktree (tools\ is not in git): the main checkout's copy
    $common = (& git -C $here rev-parse --path-format=absolute --git-common-dir) 2>$null
    if ($common) { $tools = Join-Path (Split-Path $common) 'tools\llvm-mingw' }
}
$cxx = Get-ChildItem $tools -Recurse -Filter 'x86_64-w64-mingw32-clang++.exe' | Select-Object -First 1
if (-not $cxx) { throw "llvm-mingw not found under tools\llvm-mingw" }
$out = "$here\out"
New-Item -ItemType Directory -Force $out | Out-Null
& $cxx.FullName -std=c++17 -O2 -Wall -shared -static -s -o "$out\version.dll" "$here\egs_mod.cpp" "$here\version.def"
if ($LASTEXITCODE -ne 0) { throw "build failed" }
"Built $out\version.dll ($((Get-Item "$out\version.dll").Length) bytes)"
if ($Install) {
    $bin = 'D:\Program Files\Epic Games\Shatterline\Bin'
    Copy-Item "$out\version.dll" "$bin\version.dll" -Force
    "Installed to $bin"
}
