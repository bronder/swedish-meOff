# One-time setup for the tab viewer: a private Python environment inside this folder and the hand-finding model.
# Nothing is installed system-wide, and nothing from your recordings is sent anywhere.
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$py = Join-Path $here '.venv\Scripts\python.exe'
if (-not (Test-Path $py)) { python -m venv (Join-Path $here '.venv') }
& $py -m pip install --upgrade pip setuptools wheel
& $py -m pip install --no-deps basic-pitch        # its own pins want TensorFlow; we use its ONNX model instead
& $py -m pip install -r (Join-Path $here 'requirements.txt')
$models = Join-Path $here 'models'; New-Item -ItemType Directory -Force $models | Out-Null
$hand = Join-Path $models 'hand_landmarker.task'
if (-not (Test-Path $hand)) {
  Invoke-WebRequest 'https://storage.googleapis.com/mediapipe-models/hand_landmarker/hand_landmarker/float16/1/hand_landmarker.task' -OutFile $hand
}
Write-Host 'Setup finished. Start the viewer with run-tab-viewer.ps1'
