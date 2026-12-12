# Packages the built DLL as a release zip in the layout Plugins Admin /
# nppPluginList expect: <PluginName>\<PluginName>.dll at the zip root.
param(
    [string]$DllPath = "$PSScriptRoot\..\build\bin64\Release\NppIphoneSync.dll",
    [string]$OutDir  = "$PSScriptRoot\..\dist",
    [string]$Suffix  = ""
)

$dll = Resolve-Path $DllPath -ErrorAction SilentlyContinue
if (-not $dll) { Write-Error "DLL not found at $DllPath - build Release first."; exit 1 }

$ver = (Get-Item $dll).VersionInfo.ProductVersion
if (-not $ver) { $ver = "0.0.0" }

$stage = Join-Path $env:TEMP "nppsync-pkg"
Remove-Item -Recurse -Force $stage -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force "$stage\NppIphoneSync" | Out-Null
Copy-Item $dll "$stage\NppIphoneSync\NppIphoneSync.dll"

New-Item -ItemType Directory -Force $OutDir | Out-Null
$zip = Join-Path (Resolve-Path $OutDir) "NppIphoneSync.$ver$Suffix.zip"
Remove-Item $zip -Force -ErrorAction SilentlyContinue
Compress-Archive -Path "$stage\NppIphoneSync" -DestinationPath $zip
Remove-Item -Recurse -Force $stage

$sha = (Get-FileHash $zip -Algorithm SHA256).Hash.ToLower()
Write-Host "Packed  : $zip"
Write-Host "SHA-256 : $sha"
