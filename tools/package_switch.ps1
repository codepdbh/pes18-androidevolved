# PES18-NX: the Switch package (Chansey's workflow, the package step), in the base's builds/ form:
#   ..\builds\<date>_<time>_<name>/
#     COPY_TO_SD_switch_pes18-nx/   pes18.nro, deko3d_shaders.bin + .idx (the prebuilt DKSH cache, -Cache), configs/,
#                                   game_root/ (empty: your extracted disc goes there)
#     pes18-nx.elf                  the unstripped ELF of this NRO (console profiles map to it)
#     source_<commit>.tgz           the source snapshot (git archive of the commit; no game data, no generated code)
#     README.txt, PACKAGE_NOTES.txt (with -Notes)
# Nothing of the game's data goes in. -GameRoot copies an extracted disc into game_root for the user's own SD card
# (never into git, never uploaded).
#   powershell -File tools/package_switch.ps1 -Name rc1 [-Build app\out\switch] [-Notes <file>] [-GameRoot <folder>]
# (katamari-nx's script before 2026-12-12: its names, configs/ and DLC step are not this port's.)
param([string]$Name = "package", [string]$Build = "app\out\switch", [string]$Notes = "", [string]$GameRoot = "",
      [string]$Cache = "")  # 2026-12-26: no shader cache unless asked for (the user: kept out of release packages)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$drive = (Get-Item $root).PSDrive
$free = $drive.Free / 1GB
if ($free -lt 2) { throw ("{0}: has {1:N1} GB free: not packaging" -f $drive.Name, $free) }
$b = Join-Path $root $Build
$nro = Join-Path $b "renut.nro"
$elf = Join-Path $b "renut"
if (-not (Test-Path $nro)) { throw "no NRO at $nro" }
if ($Cache) {
    $Cache = Join-Path $root $Cache
    if (-not (Test-Path $Cache) -or -not (Test-Path "$Cache.idx")) { throw "no DKSH cache and index at $Cache" }
}
$stamp = Get-Date -Format "yyyy-MM-dd_HHmm"
$out = Join-Path (Split-Path -Parent $root) "builds\${stamp}_$Name"
$sd = Join-Path $out "COPY_TO_SD_switch_pes18-nx"
New-Item -ItemType Directory -Force $sd, (Join-Path $sd "game_root") | Out-Null
Copy-Item $nro (Join-Path $sd "pes18.nro")
if ($Cache) {
    Copy-Item $Cache (Join-Path $sd "deko3d_shaders.bin")
    Copy-Item "$Cache.idx" (Join-Path $sd "deko3d_shaders.bin.idx")
}
# The test settings (dist/switch/configs): the player copies one over pes18.toml; none is read under its own name.
New-Item -ItemType Directory -Force (Join-Path $sd "configs") | Out-Null
Copy-Item (Join-Path $root "dist\switch\configs\*.toml") (Join-Path $sd "configs")
if ($GameRoot) {
    $need = ((Get-ChildItem $GameRoot -Recurse -File | Measure-Object -Sum Length).Sum + 1GB) / 1GB
    if ($drive.Free / 1GB -lt $need) { throw ("too little space for the game files ({0:N1} GB needed)" -f $need) }
    & robocopy $GameRoot (Join-Path $sd "game_root") /E /NFL /NDL /NJH /NJS /NP | Out-Null
    if ($LASTEXITCODE -ge 8) { throw "robocopy of the game files failed ($LASTEXITCODE)" }
} else {
    Set-Content -Path (Join-Path $sd "game_root\PUT_YOUR_GAME_FILES_HERE.txt") -Encoding ascii -Value `
        "Extract your own PES 2018 (Xbox 360) disc here: default.xex and the rest (README.txt)."
}
if (Test-Path $elf) { Copy-Item $elf (Join-Path $out "pes18-nx.elf") }
Copy-Item (Join-Path $root "dist\switch\README.txt") $out
if ($Notes) { Copy-Item $Notes (Join-Path $out "PACKAGE_NOTES.txt") }
Push-Location $root
try {
    $sha = (& git rev-parse --short=12 HEAD).Trim()
    & git archive --format=tar.gz -o (Join-Path $out "source_$sha.tgz") HEAD
} finally { Pop-Location }
# 2026-12-22: Lossless Scaling files and LSFG caches made from them are the player's own: never in a package
$lsfg = Get-ChildItem -Recurse $out | Where-Object { $_.Name -like 'Lossless*.dll' -or $_.Name -eq 'lsfg-vk.dll' -or $_.FullName -match '[\\/]lsfg[\\/]' }
if ($lsfg) { throw "package refused: Lossless/LSFG files in it: $($lsfg.FullName -join ', ')" }
$md5 = (Get-FileHash -Algorithm MD5 (Join-Path $sd "pes18.nro")).Hash.ToLower()
Write-Output "package: $out"
Write-Output ("NRO {0:N1} MB, md5 {1}; commit {2}" -f ((Get-Item (Join-Path $sd "pes18.nro")).Length / 1MB), $md5, $sha)
Get-ChildItem -Recurse $out | Where-Object { -not $_.PSIsContainer } | Select-Object FullName, Length | Format-Table -AutoSize
