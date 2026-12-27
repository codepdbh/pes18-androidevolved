# ilomilo-nx (2026-11-25): app/out/pc/renut.exe (the Vulkan back end) started under RenderDoc (renderdoccmd capture)
# with qrenderdoc running tools/rdc_trigger.py, which connects to it and takes captures -Times seconds after connecting
# (as tools/run_ryujinx_rdc.ps1 does for Ryujinx; the app's own trigger, banjo_renderdoc_game_s, reported its capture
# FAILED on the first try): the PC's picture as the reference for a Switch-only fault seen in a Ryujinx capture.
# The window is shown (Renut presents only with a swapchain). Stops only the processes it started (found by path).
#   powershell -File tools/run_pc_rdc.ps1 -Seconds 60 -Name pc_rdc1 -Times "25" [-Extra "--input_script=..."]
param([int]$Seconds = 60, [string]$Name = "pc_rdc", [string]$Times = "25", [string]$Extra = "",
      [string]$Game = "", [string]$Backend = "vulkan")  # PES18-NX (2026-12-18): -Backend d3d12 needs no Vulkan layer registration
$root = Split-Path -Parent $PSScriptRoot
# PES18-NX: the game folder defaults to app/assets (the junction to the player's extracted disc; never a path in the tree)
if (-not $Game) { $Game = Join-Path $root "app/assets" }
$rdcDir = if ($env:RENDERDOC_DIR) { $env:RENDERDOC_DIR } else { "D:\Banjo kazooie port\tools\RenderDoc_1.46_64" }
$dir = Join-Path $root "app\out\pc"
$exe = Join-Path $dir "renut.exe"
$out = Join-Path $root "out\pc_runs\$Name"
New-Item -ItemType Directory -Force $out | Out-Null
$log = Join-Path $out "$Name.log"
Remove-Item $log -ErrorAction SilentlyContinue
$args = @("capture", "-d", $dir, "-c", (Join-Path $out "pc"), $exe,
          "--log_file=$log", "--audio_mute=true", "--window_start_minimized=false", "--fullscreen=false",
          "--game_data_root=$Game", "--user_data_root=$root/out/pc_user", "--renut_gpu_backend=$Backend",
          "--log_file_writer=false") + @($Extra -split ' ' | Where-Object { $_ })
$args = @($args | ForEach-Object { if ($_ -match ' ' -and $_ -notmatch '^".*"$') { '"' + $_ + '"' } else { $_ } })
$started = Get-Date
# PES18-NX (2026-12-12): the game's StartTime can read a little earlier than $started (renderdoccmd creates it at
# once), so the -ge filter below found nothing: the game ran on past -Seconds and the next run attached to it. The
# renut processes already running are noted here and left out instead.
$before = @(Get-Process -Name renut -ErrorAction SilentlyContinue | ForEach-Object { $_.Id })
$p = Start-Process -FilePath (Join-Path $rdcDir "renderdoccmd.exe") -ArgumentList $args -WorkingDirectory $dir -PassThru `
     -RedirectStandardError (Join-Path $out "stderr.txt") -RedirectStandardOutput (Join-Path $out "stdout.txt")
$env:RDC_OUT = $out
$env:RDC_TIMES = $Times
$q = Start-Process -FilePath (Join-Path $rdcDir "qrenderdoc.exe") -ArgumentList @("--python", "`"$(Join-Path $root 'tools\rdc_trigger.py')`"") `
     -PassThru -WindowStyle Minimized
Write-Output ("started renderdoccmd pid {0} and qrenderdoc pid {1}" -f $p.Id, $q.Id)
Start-Sleep -Seconds 3
# PES18-NX: renderdoccmd may create the game after the 3 s above: looked for until it is there (30 s at most).
# PES18-NX (2026-12-12, on C:): the game is the renut.exe whose parent is this run's renderdoccmd (the name / Path test
# found nothing on this PC and the games ran on past -Seconds); kept as process ids, polled with Get-Process -Id.
$gameIds = @()
for ($i = 0; $i -lt 15 -and -not $gameIds.Count; ++$i) {
  $gameIds = @(Get-CimInstance Win32_Process -Filter "ParentProcessId = $($p.Id) AND Name = 'renut.exe'" |
               ForEach-Object { [int]$_.ProcessId } | Where-Object { $before -notcontains $_ })
  if (-not $gameIds.Count) { Start-Sleep -Seconds 2 }
}
if (-not $gameIds.Count) { Write-Output "the game's process was not found: stopping the capture tool's own processes" }
$deadline = (Get-Date).AddSeconds($Seconds)
while ((Get-Date) -lt $deadline -and $gameIds.Count -and (Get-Process -Id $gameIds[0] -ErrorAction SilentlyContinue)) {
  Start-Sleep -Seconds 2
}
foreach ($id in $gameIds) {
  if (Get-Process -Id $id -ErrorAction SilentlyContinue) { Stop-Process -Id $id -Force; Write-Output "stopped renut pid $id after $Seconds s" }
}
Start-Sleep -Seconds 3
foreach ($x in @($q, $p)) { if (-not $x.HasExited) { Stop-Process -Id $x.Id -Force -ErrorAction SilentlyContinue } }
# PES18-NX: qrenderdoc starts an adb server from its own plugins folder; this run's (started since $started) is stopped.
Get-Process -Name adb -ErrorAction SilentlyContinue |
  Where-Object { $_.Path -and $_.Path.StartsWith($rdcDir, [StringComparison]::OrdinalIgnoreCase) -and $_.StartTime -ge $started.AddSeconds(-5) } |
  ForEach-Object { Stop-Process -Id $_.Id -Force -ErrorAction SilentlyContinue }
Get-Content (Join-Path $out "trigger.txt") -ErrorAction SilentlyContinue
