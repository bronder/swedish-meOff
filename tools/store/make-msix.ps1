# Builds an MSIX (or a loose-file layout for local testing) from a Release build made with -DSHRED_STATIC_RUNTIME=ON.
#   powershell -File tools/store/make-msix.ps1 -Build build-store -Out out [-Version 0.4.2.0] [-Name ...] [-Publisher "CN=..."] [-Pack]
param([Parameter(Mandatory)][string]$Build, [Parameter(Mandatory)][string]$Out, [string]$Version='0.4.1.0',
      [string]$Name='DoubleSlopStudiosLLC.shred-meOff', [string]$Publisher='CN=FFF6985C-780C-45EA-9559-F9CE39A95EF7', [string]$PublisherDisplay='Double Slop Studios LLC', [switch]$Pack)
$ErrorActionPreference='Stop'
$root=Resolve-Path "$PSScriptRoot/../.."
$layout=Join-Path $Out 'layout'; Remove-Item $layout -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory "$layout/Assets" -Force | Out-Null
Copy-Item "$Build/AmpSim_artefacts/Release/Standalone/shred-meOff.exe","$Build/AmpSim_artefacts/Release/Standalone/shrednam_base.dll","$Build/AmpSim_artefacts/Release/Standalone/shrednam_avx2.dll" $layout
Copy-Item "$root/LICENSE","$root/tools/release/THIRD-PARTY-NOTICES.txt" $layout
$png="$root/Source/UI/icon/shred-meoff-512.png"
Add-Type -AssemblyName System.Drawing
function Resize($w,$h,$f){ $s=[Drawing.Image]::FromFile($png); $b=New-Object Drawing.Bitmap $w,$h; $g=[Drawing.Graphics]::FromImage($b)
  $g.InterpolationMode='HighQualityBicubic'; $g.DrawImage($s,0,0,$w,$h); $b.Save("$layout/Assets/$f",[Drawing.Imaging.ImageFormat]::Png); $g.Dispose();$b.Dispose();$s.Dispose() }
Resize 50 50 StoreLogo.png; Resize 150 150 Square150.png; Resize 44 44 Square44.png
(Get-Content "$PSScriptRoot/AppxManifest.template.xml" -Raw).Replace('@NAME@',$Name).Replace('@PUBLISHER@',$Publisher).Replace('@PUBLISHERDISPLAY@',$PublisherDisplay).Replace('@VERSION@',$Version) | Set-Content "$layout/AppxManifest.xml" -Encoding utf8
if($Pack){ $mk=(Get-ChildItem "${env:ProgramFiles(x86)}/Windows Kits/10/bin/*/x64/makeappx.exe"|Sort-Object FullName|Select-Object -Last 1).FullName
  & $mk pack /d $layout /p (Join-Path $Out 'shred-meOff.msix') /o }
