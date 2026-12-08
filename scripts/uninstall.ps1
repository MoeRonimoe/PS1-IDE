# Entfernt eine mit install.ps1 installierte PS1 IDE: Programmordner, Verknuepfungen und den
# Eintrag unter "Apps". Projekte bleiben immer erhalten; Einstellungen, Toolchain und
# Download-Cache (%APPDATA%\PS1IDE) nur auf Wunsch.
# Aufruf ueber "Apps" in den Windows-Einstellungen oder:
#   powershell -NoProfile -ExecutionPolicy Bypass -File scripts\uninstall.ps1 [-Quiet] [-RemoveData]
param(
  # ohne Rueckfragen (Einstellungen und Toolchain bleiben, ausser mit -RemoveData)
  [switch]$Quiet,
  [switch]$RemoveData,
  # fuer Tests: Verknuepfungen in diesem Ordner statt im Startmenue/auf dem Desktop
  [string]$ShortcutDir,
  # fuer Tests: den Eintrag unter "Apps" (Registry) nicht anfassen
  [switch]$NoRegister
)
$ErrorActionPreference = 'Stop'
$Dir = Split-Path -Parent $PSScriptRoot
$UninstallKey = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\PS1IDE'
$DataDir = if ($env:PS1IDE_DATA) { $env:PS1IDE_DATA } else { Join-Path $env:APPDATA 'PS1IDE' }

# German umlauts without depending on the script file's encoding (PowerShell 5 reads it as ANSI)
$ae = [char]0xE4; $oe = [char]0xF6; $ue = [char]0xFC; $ss = [char]0xDF
Add-Type -AssemblyName System.Windows.Forms
function Show-Message([string]$text, [string]$buttons = 'OK', [string]$kind = 'Information') {
  if ($Quiet) { Write-Host $text; return 'Yes' }
  return [string][System.Windows.Forms.MessageBox]::Show($text, 'PS1 IDE deinstallieren', $buttons, $kind)
}

# never delete a development checkout or something that is not the IDE
if ((Test-Path (Join-Path $Dir '.git')) -or -not (Test-Path (Join-Path $Dir 'src\main\main.js'))) {
  Show-Message "$Dir ist keine installierte PS1 IDE (Git-Arbeitsordner oder unbekannter Ordner).`nHier wird nichts gel$($oe)scht." 'OK' 'Warning' | Out-Null
  exit 1
}
$running = Get-Process electron -ErrorAction SilentlyContinue | Where-Object { $_.Path -and $_.Path.StartsWith("$Dir\", 'OrdinalIgnoreCase') }
if ($running) {
  Show-Message "Die PS1 IDE l$($ae)uft noch. Bitte erst schlie$($ss)en und dann erneut deinstallieren." 'OK' 'Warning' | Out-Null
  exit 1
}
if ((Show-Message "PS1 IDE aus $Dir entfernen?`n`nDeine Projekte bleiben erhalten." 'YesNo' 'Question') -ne 'Yes') { exit 0 }

$removeData = [bool]$RemoveData
if (-not $Quiet -and (Test-Path $DataDir)) {
  $mb = [int]((Get-ChildItem -LiteralPath $DataDir -Recurse -File -Force -ErrorAction SilentlyContinue | Measure-Object Length -Sum).Sum / 1MB)
  $answer = Show-Message "Auch Einstellungen, Toolchain und Download-Cache l$($oe)schen ($mb MB in $DataDir)?`n`nNein: Bei einer neuen Installation ist alles sofort wieder da." 'YesNo' 'Question'
  $removeData = $answer -eq 'Yes'
}

# shortcuts that point into this installation
$shell = New-Object -ComObject WScript.Shell
$linkDirs = if ($ShortcutDir) { @($ShortcutDir) } else { @([Environment]::GetFolderPath('Programs'), [Environment]::GetFolderPath('Desktop')) }
foreach ($d in $linkDirs) {
  $file = Join-Path $d 'PS1 IDE.lnk'
  if ((Test-Path $file) -and $shell.CreateShortcut($file).Arguments -like "*$Dir*") { Remove-Item -Force $file }
}

if (-not $NoRegister -and (Test-Path $UninstallKey)) {
  if ((Get-ItemProperty $UninstallKey).InstallLocation -eq $Dir) { Remove-Item -Recurse -Force $UninstallKey }
}

if ($removeData -and (Test-Path $DataDir)) { & cmd.exe /d /c "rmdir /s /q `"$DataDir`"" }

# the folder this script lives in: PowerShell has read the script already, so it can go
Set-Location $env:TEMP
& cmd.exe /d /c "rmdir /s /q `"$Dir`""
if (Test-Path $Dir) {
  Show-Message "Einige Dateien in $Dir konnten nicht gel$($oe)scht werden. Bitte den Ordner von Hand entfernen." 'OK' 'Warning' | Out-Null
  exit 1
}
Show-Message 'Die PS1 IDE wurde entfernt.' | Out-Null
