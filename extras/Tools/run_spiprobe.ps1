# Runs the SpiProbe example and records the SPI bus with a Saleae Logic driven by the MCP server of Logic 2.
#
#   .\run_spiprobe.ps1 -Port COM3 -OutDir cap_spi
#
# Channels of the analyzer: 1 = CS, 2 = SCK, 3 = MISO, 4 = MOSI (5 = PD, 6 = INT, 7 = MODE for the context). Channel 0 is not recorded.
# The list of the frames is read first (letter L; opening the port resets the Due). Then the port is opened again (reset) and closed at once: the sketch sends the
# frames by itself 7 s after its reset, while the capture runs with the serial port CLOSED (an open serial port made the old USB analyzer fail with "ReadTimeout").
# Result in OutDir: spi.log (list of the frames) and digital_1.bin ... digital_7.bin. Then:  python analyze_spi_probe.py OutDir

param(
  [Parameter(Mandatory = $true)][string]$Port,
  [Parameter(Mandatory = $true)][string]$OutDir,
  [double]$SampleRate = 24000000,
  [int]$Seconds = 12,
  [string]$LogicUrl = 'http://127.0.0.1:10530/'
)
$ErrorActionPreference = 'Stop'
New-Item -ItemType Directory -Force $OutDir | Out-Null
$OutDir = (Resolve-Path $OutDir).Path
$channels = @(1, 2, 3, 4, 5, 6, 7)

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
function Open-Board() {
  $script:serial = New-Object System.IO.Ports.SerialPort $Port, 115200, 'None', 8, 'One'
  $script:serial.DtrEnable = $true; $script:serial.ReadTimeout = 500; $script:serial.Open()
  if (-not (Read-Serial 'READY' 15).Contains('READY')) { $script:serial.Close(); throw 'The sketch did not answer READY (is SpiProbe flashed?)' }
}

Open-Board
$serial.Write('L'); $log = Read-Serial 'DONE' 20
$serial.Close()
if (-not $log.Contains('DONE')) { throw 'The list of the frames is incomplete' }
Set-Content -Path (Join-Path $OutDir 'spi.log') -Value $log -Encoding utf8

for ($attempt = 1; ; $attempt++) {
  Open-Board; $serial.Close()                                                          # Reset of the Due: it sends the frames by itself 7 s later. The port stays closed
  Start-Sleep -Milliseconds 300
  $cap = (Invoke-Logic 'start_capture' @{ logicDeviceConfiguration = @{ logicChannels = @{ digitalChannels = $channels }; digitalSampleRate = $SampleRate }
                                          captureConfiguration = @{ timedCaptureMode = @{ durationSeconds = $Seconds } } }).captureId
  try { [void](Invoke-Logic 'wait_capture' @{ captureId = $cap } ($Seconds + 60)); break }
  catch {
    if ($attempt -ge 4) { throw }
    Write-Warning "Capture failed ($($_.Exception.Message.Split([char]10)[0])), attempt ${attempt}: trying again"
    try { [void](Invoke-Logic 'close_capture' @{ captureId = $cap } 30) } catch { }
  }
}
[void](Invoke-Logic 'export_raw_data_binary' @{ captureId = $cap; directory = $OutDir; logicChannels = @{ digitalChannels = $channels }; analogDownsampleRatio = 1 } 300)
[void](Invoke-Logic 'close_capture' @{ captureId = $cap } 60)
Get-ChildItem $OutDir | Select-Object Name, Length
