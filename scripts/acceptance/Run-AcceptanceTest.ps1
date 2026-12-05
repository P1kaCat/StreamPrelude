<#
.SYNOPSIS
  StreamPrelude end-to-end acceptance test against a running OBS Studio.

.DESCRIPTION
  Requires a real OBS instance (this is NOT a unit test) with:
    * StreamPrelude installed and a "Stream Introduction" source in the current scene,
    * a profile (-ProfileName, default "Acceptance") configured with a 300 s intro video,
      a 300 s countdown, a 30 s overtime video and a destination scene,
    * obs-websocket enabled (Tools > WebSocket Server Settings).

  Implements the main acceptance scenario of the specification:
    1-4  start the intro, 5 check countdown/wall-clock synchronization,
    6-7  wait for the automatic switch to overtime,
    8    let the overtime loop N times (default 120 x 30 s = 60 min),
    9    check OBS memory growth, 10-11 go live and check the program scene,
    12-13 restart and check the countdown is back at its full value.

  Works with Windows PowerShell 5.1 and PowerShell 7 (uses .NET ClientWebSocket).

.EXAMPLE
  ./Run-AcceptanceTest.ps1 -Password 'secret' -DestinationScene 'Gameplay'
.EXAMPLE
  ./Run-AcceptanceTest.ps1 -Password 'secret' -DestinationScene 'Gameplay' -OvertimeLoops 4   # quick run
#>
[CmdletBinding()]
param(
    [string] $Url = 'ws://127.0.0.1:4455',
    [string] $Password = '',
    [string] $ProfileName = 'Acceptance',
    [Parameter(Mandatory)] [string] $DestinationScene,
    [int] $CountdownSeconds = 300,
    [int] $OvertimeLoops = 120,
    [double] $MaxDriftSeconds = 0.25,
    [double] $MaxMemoryGrowthMB = 64,
    [string] $ReportPath = "$PSScriptRoot/acceptance-report.txt"
)

$ErrorActionPreference = 'Stop'
$script:Failures = 0
$script:Report = New-Object System.Collections.Generic.List[string]

function Log([string] $msg) { $line = "[{0:HH:mm:ss}] {1}" -f (Get-Date), $msg; Write-Host $line; $script:Report.Add($line) }
function Check([bool] $cond, [string] $what) {
    if ($cond) { Log "PASS  $what" } else { Log "FAIL  $what"; $script:Failures++ }
}

# ------------------------------------------------------------ websocket ---
Add-Type -AssemblyName System.Net.WebSockets -ErrorAction SilentlyContinue
$ws = New-Object System.Net.WebSockets.ClientWebSocket
$ws.Options.AddSubProtocol('obswebsocket.json')
$ct = [Threading.CancellationToken]::None

function Receive-Json {
    $buffer = New-Object byte[] 65536
    $ms = New-Object IO.MemoryStream
    do {
        $seg = New-Object ArraySegment[byte] -ArgumentList (, $buffer)
        $r = $ws.ReceiveAsync($seg, $ct).GetAwaiter().GetResult()
        $ms.Write($buffer, 0, $r.Count)
    } while (-not $r.EndOfMessage)
    return [Text.Encoding]::UTF8.GetString($ms.ToArray()) | ConvertFrom-Json
}

function Send-Json($obj) {
    $bytes = [Text.Encoding]::UTF8.GetBytes(($obj | ConvertTo-Json -Depth 10 -Compress))
    $seg = New-Object ArraySegment[byte] -ArgumentList (, $bytes)
    $ws.SendAsync($seg, [Net.WebSockets.WebSocketMessageType]::Text, $true, $ct).GetAwaiter().GetResult() | Out-Null
}

$script:RequestId = 0
function Invoke-Obs([string] $type, $data = @{}) {
    $script:RequestId++
    $id = "req$script:RequestId"
    Send-Json @{ op = 6; d = @{ requestType = $type; requestId = $id; requestData = $data } }
    while ($true) {
        $msg = Receive-Json
        if ($msg.op -eq 7 -and $msg.d.requestId -eq $id) {
            if (-not $msg.d.requestStatus.result) { throw "OBS request $type failed: $($msg.d.requestStatus.comment)" }
            return $msg.d.responseData
        }
    }
}

function Invoke-Prelude([string] $type, $data = @{}) {
    $r = Invoke-Obs 'CallVendorRequest' @{ vendorName = 'StreamPrelude'; requestType = $type; requestData = $data }
    return $r.responseData
}

$ws.ConnectAsync([Uri] $Url, $ct).GetAwaiter().GetResult()
$hello = Receive-Json
$identify = @{ rpcVersion = 1; eventSubscriptions = 0 }
if ($hello.d.authentication) {
    $sha = [Security.Cryptography.SHA256]::Create()
    $secret = [Convert]::ToBase64String($sha.ComputeHash([Text.Encoding]::UTF8.GetBytes($Password + $hello.d.authentication.salt)))
    $identify.authentication = [Convert]::ToBase64String($sha.ComputeHash([Text.Encoding]::UTF8.GetBytes($secret + $hello.d.authentication.challenge)))
}
Send-Json @{ op = 1; d = $identify }
$identified = Receive-Json
if ($identified.op -ne 2) { throw 'obs-websocket identification failed' }
Log "Connected to $Url"

$obs = Get-Process -Name obs64, obs -ErrorAction SilentlyContinue | Select-Object -First 1
function MemMB { if ($obs) { $obs.Refresh(); [math]::Round($obs.PrivateMemorySize64 / 1MB, 1) } else { 0 } }

# ---------------------------------------------------------------- steps ---
$set = Invoke-Prelude 'SetActiveProfile' @{ profileName = $ProfileName }
Check ($set.ok -eq $true) "1-3 profile '$ProfileName' active"
Invoke-Prelude 'StopIntro' | Out-Null
Start-Sleep -Seconds 1

$sw = [Diagnostics.Stopwatch]::StartNew()
$start = Invoke-Prelude 'StartIntro'
Check ($start.ok -eq $true) '4 intro started'

# Wait until running (preloading may take a moment)
do { Start-Sleep -Milliseconds 200; $st = Invoke-Prelude 'GetStatus' } while ($st.state -eq 'PRELOADING' -and $sw.Elapsed.TotalSeconds -lt 15)
Check ($st.state -eq 'INTRO_RUNNING') "4 state INTRO_RUNNING (got $($st.state))"
$t0 = $sw.Elapsed.TotalSeconds
$e0 = $st.elapsedMs / 1000.0
$memStart = MemMB
Log "OBS private memory at start: $memStart MB"

# 5. Synchronization: plugin elapsed vs. wall clock, sampled every 10 s.
$maxDrift = 0.0
$maxResync = 0
while ($true) {
    Start-Sleep -Seconds 10
    $st = Invoke-Prelude 'GetStatus'
    if ($st.state -ne 'INTRO_RUNNING') { break }
    $drift = [math]::Abs(($st.elapsedMs / 1000.0 - $e0) - ($sw.Elapsed.TotalSeconds - $t0))
    $maxDrift = [math]::Max($maxDrift, $drift)
    $vd = [math]::Abs([double] $st.stats.lastIntroDriftMs) / 1000.0
    Log ("  remaining {0,7:N1}s  timer drift {1:N3}s  video drift {2:N3}s  resyncs {3}" -f ($st.remainingMs / 1000.0), $drift, $vd, $st.stats.introResyncs)
}
# Measurement precision is bounded by the websocket round trip (~ms).
Check ($maxDrift -le $MaxDriftSeconds) ("5 countdown vs wall clock max drift {0:N3}s <= {1}s" -f $maxDrift, $MaxDriftSeconds)
$wallAtSwitch = $sw.Elapsed.TotalSeconds - $t0 + $e0
Check ([math]::Abs($wallAtSwitch - $CountdownSeconds) -le 11) ("6 countdown ended after ~{0:N1}s" -f $wallAtSwitch)

# 7. Automatic overtime
do { Start-Sleep -Milliseconds 250; $st = Invoke-Prelude 'GetStatus' } while ($st.state -eq 'TRANSITION_TO_OVERTIME')
Check ($st.state -eq 'OVERTIME_RUNNING') "7 automatic switch to OVERTIME_RUNNING (got $($st.state))"
Check ($st.countdownExpired -eq $true) '7 countdown expired flag'

# 8. Loops
$loops0 = [int] $st.stats.overtimeLoops
$stall0 = [int] $st.stats.overtimeStallTicks
Log "Waiting for $OvertimeLoops overtime loops..."
while ($true) {
    Start-Sleep -Seconds 15
    $st = Invoke-Prelude 'GetStatus'
    $loops = [int] $st.stats.overtimeLoops - $loops0
    Log ("  overtime {0:N0}s  loops {1}  stall ticks {2}  memory {3} MB" -f ($st.overtimeMs / 1000.0), $loops, ([int] $st.stats.overtimeStallTicks - $stall0), (MemMB))
    if ($st.state -ne 'OVERTIME_RUNNING') { break }
    if ($loops -ge $OvertimeLoops) { break }
}
Check ($st.state -eq 'OVERTIME_RUNNING') '8 overtime still running'
Check ($loops -ge $OvertimeLoops) "8 $loops loops completed"
$stalls = [int] $st.stats.overtimeStallTicks - $stall0
Log "  measured loop stall ticks (frames where the loop was not playing): $stalls"

# 9. Memory
$memEnd = MemMB
Check (($memEnd - $memStart) -le $MaxMemoryGrowthMB) ("9 OBS memory growth {0:N1} MB <= {1} MB" -f ($memEnd - $memStart), $MaxMemoryGrowthMB)

# 10-11. Go live
$live = Invoke-Prelude 'GoLive'
Check ($live.ok -eq $true) '10 GoLive accepted'
$deadline = (Get-Date).AddSeconds(15)
do { Start-Sleep -Milliseconds 250; $st = Invoke-Prelude 'GetStatus' } while ($st.state -eq 'TRANSITION_TO_LIVE' -and (Get-Date) -lt $deadline)
Check ($st.state -eq 'COMPLETED') "11 state COMPLETED (got $($st.state))"
$scene = Invoke-Obs 'GetCurrentProgramScene'
Check ($scene.currentProgramSceneName -eq $DestinationScene) "11 program scene is '$DestinationScene' (got '$($scene.currentProgramSceneName)')"

# 12-13. Restart
$again = Invoke-Prelude 'StartIntro'
Check ($again.ok -eq $true) '12 restart accepted'
do { Start-Sleep -Milliseconds 200; $st = Invoke-Prelude 'GetStatus' } while ($st.state -eq 'PRELOADING')
Check ($st.state -eq 'INTRO_RUNNING') '13 running again'
Check (($CountdownSeconds * 1000 - $st.remainingMs) -lt 2000) ("13 countdown restarted from full value (remaining {0:N1}s)" -f ($st.remainingMs / 1000.0))
Check ([int] $st.overtimeMs -eq 0) '13 overtime reset'
Invoke-Prelude 'StopIntro' | Out-Null

$ws.CloseAsync([Net.WebSockets.WebSocketCloseStatus]::NormalClosure, 'done', $ct).GetAwaiter().GetResult()
Log ("RESULT: {0}" -f $(if ($script:Failures -eq 0) { 'ALL CHECKS PASSED' } else { "$script:Failures CHECK(S) FAILED" }))
$script:Report | Set-Content -Path $ReportPath -Encoding UTF8
exit $script:Failures

