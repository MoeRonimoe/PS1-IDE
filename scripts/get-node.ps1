# Laedt eine portable Node.js-Version nach .tools\node (fuer start.cmd) und prueft ihre Pruefsumme.
# Aufruf: powershell -NoProfile -ExecutionPolicy Bypass -File scripts\get-node.ps1 [-Version 26.14.0]
param([string]$Version = '26.14.0')
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12

$root = Split-Path -Parent $PSScriptRoot
$tools = Join-Path $root '.tools'
$arch = if ($env:PROCESSOR_ARCHITECTURE -eq 'ARM64') { 'arm64' } else { 'x64' }
$name = "node-v$Version-win-$arch"
$base = "https://nodejs.org/dist/v$Version"

New-Item -ItemType Directory -Force $tools | Out-Null
$zip = Join-Path $tools "$name.zip"
Write-Host "Lade $base/$name.zip ..."
Invoke-WebRequest -UseBasicParsing "$base/$name.zip" -OutFile $zip

$sums = (Invoke-WebRequest -UseBasicParsing "$base/SHASUMS256.txt").Content
$hash = (Get-FileHash $zip -Algorithm SHA256).Hash.ToLower()
if ($sums -notmatch "(?m)^$hash\s+$([regex]::Escape("$name.zip"))\s*$") {
  Remove-Item $zip
  throw "Pruefsumme von $name.zip stimmt nicht."
}

Expand-Archive -Force $zip $tools
$target = Join-Path $tools 'node'
if (Test-Path $target) { Remove-Item -Recurse -Force $target }
Move-Item (Join-Path $tools $name) $target
Remove-Item $zip
Write-Host "Node.js $Version liegt in $target"
