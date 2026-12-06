# Runs one section of the AudioSweep example and captures the AUDIO_OUT pin with a Saleae Logic driven by the MCP server of Logic 2.
#
#   .\run_sweep.ps1 -Section E -Port COM3 -OutDir cap_E       (sections: E F G P Q V S T W X Y Z, see AudioSweep.ino)
#
# Needs: the AudioSweep sketch on the board, Logic 2 open with its MCP server enabled (http://127.0.0.1:10530), AUDIO_OUT wired to channel 0 of the analyzer.
# How it works:
#   1. The serial port is opened (this resets the Due) and the timetable of the sketch is read (letter L): it is computed without playing anything.
#   2. The capture is started, the letter of the section is sent, then the port is CLOSED: the sketch prints nothing while it plays. With the port open during
#      the capture the old USB analyzer failed with "DEVICE_ERROR ReadTimeout" every time (the capture is repeated if it fails anyway).
#   3. The capture is exported in binary. Result in OutDir: sweep.log (timetable of all the sections), section.txt and digital_0.bin.
# Then:  python analyze_audio_sweep.py OutDir

param(
  [Parameter(Mandatory = $true)][ValidateSet('E', 'F', 'G', 'P', 'Q', 'V', 'S', 'T', 'W', 'X', 'Y', 'Z')][string]$Section,
  [Parameter(Mandatory = $true)][string]$Port,
  [Parameter(Mandatory = $true)][string]$OutDir,
  [double]$SampleRate = 8000000,
  [int]$Seconds = 0,                                                                   # Capture length (default: according to the section)
  [string]$LogicUrl = 'http://127.0.0.1:10530/'
)
$ErrorActionPreference = 'Stop'
New-Item -ItemType Directory -Force $OutDir | Out-Null
$OutDir = (Resolve-Path $OutDir).Path
if ($Seconds -le 0) { $Seconds = @{ E = 80; F = 45; G = 50; P = 30; Q = 30; V = 25; S = 30; T = 25; W = 58; X = 58; Y = 58; Z = 58 }[$Section] }

function Invoke-Logic([string]$tool, $arguments = @{}, [int]$timeout = 60) {
  $body = @{ jsonrpc = '2.0'; id = 1; method = 'tools/call'; params = @{ name = $tool; arguments = $arguments } } | ConvertTo-Json -Depth 12 -Compress
  $h = @{ 'Content-Type' = 'application/json'; 'Accept' = 'application/json, text/event-stream' }
  $r = Invoke-WebRequest -Uri $LogicUrl -Method Post -Headers $h -Body $body -UseBasicParsing -TimeoutSec $timeout | Select-Object -ExpandProperty Content | ConvertFrom-Json
  if ($r.result.isError) { throw "Logic $tool failed: $($r.result.content[0].text)" }
  return $r.result.structuredContent
}
function Read-Serial([string]$waitFor, [int]$timeoutSec) {
  $text = ''; $end = (Get-Date).AddSeconds($timeoutSec)
  while ((Get-Date) -lt $end) { try { $text += $script:serial.ReadExisting() } catch { }; if ($text.Contains($waitFor)) { break }; Start-Sleep -Milliseconds 50 }
  return $text
}
function Open-Board() {                                                                # Opening the port resets the Due: wait for the banner of the sketch
  $script:serial = New-Object System.IO.Ports.SerialPort $Port, 115200, 'None', 8, 'One'
  $script:serial.DtrEnable = $true; $script:serial.ReadTimeout = 500; $script:serial.Open()
  if (-not (Read-Serial 'READY' 15).Contains('READY')) { $script:serial.Close(); throw 'The sketch did not answer READY (is AudioSweep flashed?)' }
}

Open-Board
$serial.Write('L'); $log = Read-Serial 'DONE' 20
if (-not $log.Contains('DONE')) { $serial.Close(); throw 'The timetable of the sketch is incomplete' }
Set-Content -Path (Join-Path $OutDir 'sweep.log') -Value $log -Encoding utf8
Set-Content -Path (Join-Path $OutDir 'section.txt') -Value $Section -Encoding ascii

for ($attempt = 1; ; $attempt++) {
  if ($attempt -gt 1) { Open-Board }
  $cap = (Invoke-Logic 'start_capture' @{ logicDeviceConfiguration = @{ logicChannels = @{ digitalChannels = @(0) }; digitalSampleRate = $SampleRate }
                                          captureConfiguration = @{ timedCaptureMode = @{ durationSeconds = $Seconds } } }).captureId
  Start-Sleep -Milliseconds 500
  $serial.Write($Section); Start-Sleep -Milliseconds 200; $serial.Close()               # The sketch plays the section: 1 s of silence, the sync beep, the sounds
  try { [void](Invoke-Logic 'wait_capture' @{ captureId = $cap } ($Seconds + 60)); break }   # The timed capture stops by itself
  catch {
    if ($attempt -ge 4) { throw }
    Write-Warning "Capture failed ($($_.Exception.Message.Split([char]10)[0])), attempt ${attempt}: trying again"
    try { [void](Invoke-Logic 'close_capture' @{ captureId = $cap } 30) } catch { }
  }
}
[void](Invoke-Logic 'export_raw_data_binary' @{ captureId = $cap; directory = $OutDir; logicChannels = @{ digitalChannels = @(0) }; analogDownsampleRatio = 1 } 300)
[void](Invoke-Logic 'close_capture' @{ captureId = $cap } 60)
Get-ChildItem $OutDir | Select-Object Name, Length
