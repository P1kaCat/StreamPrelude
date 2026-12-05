<#
.SYNOPSIS
  Generates the media used by the acceptance test with FFmpeg.

.DESCRIPTION
  * intro.mp4     : 300 s, 1920x1080@60, H.264 + AAC, a burnt-in running clock so that
                    video/countdown synchronization can be checked visually.
  * overtime.mp4  : 30 s, seamlessly loopable (static color field + a sine tone whose
                    period divides 30 s, so the loop point is inaudible).
  Requires ffmpeg in PATH (https://ffmpeg.org). Original files are never modified by
  StreamPrelude; these are just test inputs.
#>
param(
    [string] $OutputDir = "$PSScriptRoot/media",
    [int] $IntroSeconds = 300,
    [int] $OvertimeSeconds = 30
)
$ErrorActionPreference = 'Stop'
if (-not (Get-Command ffmpeg -ErrorAction SilentlyContinue)) { throw 'ffmpeg not found in PATH' }
New-Item -ItemType Directory -Force -Path $OutputDir | Out-Null

$intro = Join-Path $OutputDir 'intro.mp4'
$overtime = Join-Path $OutputDir 'overtime.mp4'

& ffmpeg -y -hide_banner -loglevel error `
    -f lavfi -i "testsrc2=size=1920x1080:rate=60:duration=$IntroSeconds" `
    -f lavfi -i "sine=frequency=440:sample_rate=48000:duration=$IntroSeconds" `
    -vf "drawtext=text='%{pts\:hms}':fontsize=96:fontcolor=white:box=1:boxcolor=black@0.6:x=(w-tw)/2:y=h-160" `
    -c:v libx264 -preset veryfast -pix_fmt yuv420p -c:a aac -b:a 160k -shortest $intro
if ($LASTEXITCODE -ne 0) { throw 'ffmpeg failed (intro)' }

# 50 Hz tone: 1500 whole periods in 30 s -> phase-continuous loop point.
& ffmpeg -y -hide_banner -loglevel error `
    -f lavfi -i "color=c=0x202040:size=1920x1080:rate=60:duration=$OvertimeSeconds" `
    -f lavfi -i "sine=frequency=50:sample_rate=48000:duration=$OvertimeSeconds" `
    -c:v libx264 -preset veryfast -pix_fmt yuv420p -c:a aac -b:a 160k -shortest $overtime
if ($LASTEXITCODE -ne 0) { throw 'ffmpeg failed (overtime)' }

Write-Host "Created:`n  $intro`n  $overtime"
