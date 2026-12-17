# Compress G: assembly animations (ultrawide CAD renders) + intro to public/AssemblyNN.mp4:
# 720x720 (intro 720x400), 24 fps, H.264, each <= 2 MB. Assembly00 = intro, 01-13 = steps (14 Wi-Fi has no video).
# Usage: powershell -ExecutionPolicy Bypass -File scripts\compress-assembly.ps1 [-Only 3,7]
param([int[]]$Only)
$ErrorActionPreference = 'Stop'

$Ffmpeg = 'C:\code\ffmpeg-8.1.1-full_build-shared\bin\ffmpeg.exe'
$Ffprobe = 'C:\code\ffmpeg-8.1.1-full_build-shared\bin\ffprobe.exe'
$SrcDir = 'G:\Shared drives\Luke\RawImages\Assembly\Animation'
$Intro = 'G:\Shared drives\Luke\RawVideos\5s-12sIntros\LukeAssemblyStepsIntro.mp4'
$OutDir = Join-Path (Split-Path -Parent $PSScriptRoot) 'public'
$DetectVf = "scale=iw/4:ih/4,gblur=sigma=1,lutyuv=y='if(gte(val,230),0,255)',cropdetect=24:2:0"
$MaxBytes = 2MB
# Per-clip square X in source px when the auto-centering picks a bad spot.
# Auto-centering averages the whole model, so a long arm pulls the square away from the action.
# 4 = cable chain at the base, 10 = top cover on the rods, 11 = gripper + its socket under the arm.
$XOverride = @{ 4 = 1300; 10 = 470; 11 = 380 }

function Even([int]$n) { $n - ($n % 2) }

# Average horizontal center of the CAD model (non-white pixels) over the clip, in source px.
function Get-CenterX([string]$src, [int]$iw) {
  $ErrorActionPreference = 'Continue' # PS 5 turns ffmpeg's stderr log into errors under Stop
  $log = & $Ffmpeg -hide_banner -i $src -vf $DetectVf -f null - 2>&1 | ForEach-Object { "$_" } | Out-String
  $crops = [regex]::Matches($log, 'crop=(\d+):(\d+):(\d+):(\d+)')
  if ($crops.Count -eq 0) { return [int]($iw / 2) }
  $frameW = [Math]::Max(1, [int]($iw / 4))
  $boxes = @($crops | ForEach-Object { @{ X = [int]$_.Groups[3].Value; W = [int]$_.Groups[1].Value } })
  $tight = @($boxes | Where-Object { $_.W -lt 0.85 * $frameW }) # ignore near-full-width frames (fades)
  if ($tight.Count -ge 8) { $boxes = $tight }
  [int]((($boxes | ForEach-Object { $_.X + $_.W / 2 } | Measure-Object -Average).Average) * 4)
}

# Encode at rising CRF until the file fits the size budget.
function Encode([string]$src, [string]$vf, [string]$out, [string]$filterFlag = '-vf') {
  foreach ($crf in 22, 24, 26, 28, 30, 32) {
    & $Ffmpeg -y -hide_banner -loglevel error -i $src -an $filterFlag $vf `
      -c:v libx264 -pix_fmt yuv420p -profile:v high -level 4.0 -crf $crf -preset slower `
      -tune animation -g 48 -movflags +faststart $out
    if ($LASTEXITCODE) { throw "ffmpeg failed: $out" }
    $len = (Get-Item -LiteralPath $out).Length
    if ($len -le $MaxBytes) { return "{0:N0} KB crf {1}" -f ($len / 1KB), $crf }
  }
  throw "still over budget at crf 32: $out"
}

if (-not (Test-Path -LiteralPath $Ffmpeg)) { throw "ffmpeg missing: $Ffmpeg" }

foreach ($n in 0..13) {
  if ($PSBoundParameters.ContainsKey('Only') -and $n -notin $Only) { continue }
  $out = Join-Path $OutDir ('Assembly{0:D2}.mp4' -f $n)
  if ($n -eq 0) {
    # Intro keeps its wide 9:5 frame (a square crop cut the title or the gripper); the page letterboxes it.
    $fc = 'scale=720:-2:flags=lanczos,fps=24'
    Write-Host "Assembly00  intro  $(Encode $Intro $fc $out)"
    continue
  }
  $src = Join-Path $SrcDir "$n.mp4"
  $wh = (& $Ffprobe -v error -select_streams v:0 -show_entries stream=width,height -of csv=p=0 $src).Split(',')
  $iw = [int]$wh[0]; $ih = [int]$wh[1]
  # Full-height square, centered on the model in X.
  $side = Even ([Math]::Min($ih, $iw))
  $x = if ($XOverride.ContainsKey($n)) { $XOverride[$n] } else { (Get-CenterX $src $iw) - $side / 2 }
  $x = Even ([Math]::Max(0, [Math]::Min($iw - $side, [int]$x)))
  $vf = "crop=${side}:${side}:${x}:0,scale=720:720:flags=lanczos,fps=24"
  Write-Host ('Assembly{0:D2}  {1}x{2} square {3} @ x {4}  {5}' -f $n, $iw, $ih, $side, $x, (Encode $src $vf $out))
}
