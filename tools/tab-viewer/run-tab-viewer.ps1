# Opens the tab viewer on a take. With no arguments it uses the newest video take in your Recordings folder.
#   .\run-tab-viewer.ps1
#   .\run-tab-viewer.ps1 -Video "C:\Users\you\AmpSim\Recordings\shred-meOff 2026-12-26 15-24-56.mp4"
param([string]$Video, [string]$Clean, [double]$Lag = 0.05)
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$py = Join-Path $here '.venv\Scripts\python.exe'
if (-not (Test-Path $py)) { Write-Host 'Run setup.ps1 first (one time).'; exit 1 }
if (-not $Video) {
  $rec = Join-Path $env:USERPROFILE 'AmpSim\Recordings'
  $Video = (Get-ChildItem $rec -Filter *.mp4 | Where-Object { $_.Name -notlike '*(louder)*' } | Sort-Object LastWriteTime -Descending | Select-Object -First 1).FullName
}
if (-not $Clean) { $Clean = [IO.Path]::ChangeExtension($Video, $null).TrimEnd('.') + ' (clean guitar).wav' }
if (-not (Test-Path $Clean)) { Write-Host "No clean guitar file next to the video: $Clean"; exit 1 }
Write-Host "Video: $Video"; Write-Host "Clean guitar: $Clean"
& $py (Join-Path $here 'tabviewer.py') --video $Video --clean $Clean --lag $Lag
