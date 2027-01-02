# Packs a Release build (configured with -DSHRED_STATIC_RUNTIME=ON -DSHRED_COMPANY=meOff) into the download zip.
#   powershell -File tools/release/package.ps1 -Build <build folder> -Out <folder>
param([Parameter(Mandatory)][string]$Build, [Parameter(Mandatory)][string]$Out, [string]$Version = '0.6.0')
$ErrorActionPreference = 'Stop'
$root = Resolve-Path "$PSScriptRoot/../.."
$art = Join-Path $Build 'AmpSim_artefacts/Release'
$stage = Join-Path $Out "shred-meOff-$Version-win64"
Remove-Item $stage -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory $stage | Out-Null
Copy-Item "$art/Standalone/shred-meOff.exe", "$art/Standalone/shrednam_base.dll", "$art/Standalone/shrednam_avx2.dll" $stage
Copy-Item "$art/VST3/shred-meOff.vst3" $stage -Recurse
Copy-Item "$root/LICENSE", "$PSScriptRoot/README.txt", "$PSScriptRoot/THIRD-PARTY-NOTICES.txt" $stage
$zip = "$stage.zip"; Remove-Item $zip -ErrorAction SilentlyContinue
Compress-Archive -Path $stage -DestinationPath $zip
Get-Item $zip | Select-Object Name, Length
(Get-FileHash $zip -Algorithm SHA256).Hash.ToLower()
