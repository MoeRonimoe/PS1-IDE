# Installiert die PS1 IDE fuer den aktuellen Benutzer (ohne Administratorrechte):
#  - kopiert diesen Ordner nach %LOCALAPPDATA%\Programs\PS1 IDE; ohne Ordner (Aufruf per
#    "irm https://raw.githubusercontent.com/MoeRonimoe/PS1-IDE/main/scripts/install.ps1 | iex")
#    wird der neueste Stand von GitHub geladen
#  - richtet Node.js und die npm-Pakete ein und baut die Oberflaeche (start.cmd --setup)
#  - legt Verknuepfungen im Startmenue und auf dem Desktop an und traegt die IDE unter
#    "Apps" ein (Deinstallation: scripts\uninstall.ps1)
# Updates holt sich die installierte IDE selbst (Hilfe > Nach Updates suchen).
#
# Aufruf: install.cmd  oder
#   powershell -NoProfile -ExecutionPolicy Bypass -File scripts\install.ps1 [-Dir <ordner>] [-NoDesktop] [-NoLaunch]
param(
  [string]$Dir = (Join-Path $env:LOCALAPPDATA 'Programs\PS1 IDE'),
  [string]$Repo = 'MoeRonimoe/PS1-IDE',
  [string]$Branch = 'main',
  [switch]$NoDesktop,
  [switch]$NoLaunch,
  # fuer Tests: Verknuepfungen in diesen Ordner statt ins Startmenue/auf den Desktop
  [string]$ShortcutDir,
  # fuer Tests: kein Eintrag unter "Apps" (Registry)
  [switch]$NoRegister,
  # fuer Tests: nur kopieren, ohne Node.js/npm/Oberflaeche
  [switch]$NoSetup
)
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12

$Dir = [IO.Path]::GetFullPath($Dir).TrimEnd('\')
$UninstallKey = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\PS1IDE'
# top-level folders that belong to the machine, not to the IDE version (as KEEP_TOP in updater.js)
$LocalDirs = @('.git', '.tools', '.update', 'node_modules', 'dist', 'toolchain', '.sentry-native')

function Test-IdeFolder([string]$path) {
  return $path -and (Test-Path (Join-Path $path 'src\main\main.js')) -and (Test-Path (Join-Path $path 'package.json'))
}

function Get-IdeFileList([string]$root) {
  $prefix = $root.TrimEnd('\').Length + 1
  Get-ChildItem -LiteralPath $root -Recurse -File -Force |
    ForEach-Object { $_.FullName.Substring($prefix).Replace('\', '/') } |
    Where-Object { $LocalDirs -notcontains $_.Split('/')[0] -and $_ -ne '.ps1ide-version.json' -and $_ -notlike '*.log' } |
    Sort-Object
}

# --- 1. where from? ---------------------------------------------------------------------------
$src = $null
$version = $null
$temp = $null
if ($PSScriptRoot -and (Test-IdeFolder (Split-Path -Parent $PSScriptRoot))) {
  $src = Split-Path -Parent $PSScriptRoot
  $git = Get-Command git -ErrorAction SilentlyContinue
  if (Test-Path (Join-Path $src '.ps1ide-version.json')) {
    # a folder install that updated itself: keep its record
    $version = Get-Content -Raw (Join-Path $src '.ps1ide-version.json') | ConvertFrom-Json
  } elseif ($git -and (Test-Path (Join-Path $src '.git'))) {
    $head = (& git -C $src log -1 --format='%H %cI' 2>$null)
    if ($head) {
      $parts = $head.Trim().Split(' ')
      $version = [ordered]@{ commit = $parts[0]; branch = $Branch; date = $parts[1] }
    }
  }
} else {
  Write-Host "Lade den neuesten Stand von github.com/$Repo ($Branch) ..."
  $temp = Join-Path $env:TEMP ('ps1ide-setup-' + [guid]::NewGuid().ToString('N').Substring(0, 8))
  New-Item -ItemType Directory -Force $temp | Out-Null
  $head = Invoke-RestMethod -UseBasicParsing -Headers @{ 'User-Agent' = 'PS1IDE-setup' } "https://api.github.com/repos/$Repo/commits/$Branch"
  Invoke-WebRequest -UseBasicParsing "https://codeload.github.com/$Repo/zip/$($head.sha)" -OutFile (Join-Path $temp 'ide.zip')
  Expand-Archive (Join-Path $temp 'ide.zip') (Join-Path $temp 'x')
  $src = (Get-ChildItem (Join-Path $temp 'x') -Directory | Select-Object -First 1).FullName
  if (-not (Test-IdeFolder $src)) { throw 'Das heruntergeladene Archiv enthaelt keine PS1 IDE.' }
  $version = [ordered]@{ commit = $head.sha; branch = $Branch; date = $head.commit.committer.date }
}

# --- 2. copy ------------------------------------------------------------------------------------
$running = Get-Process electron -ErrorAction SilentlyContinue | Where-Object { $_.Path -and $_.Path.StartsWith("$Dir\", 'OrdinalIgnoreCase') }
if ($running) { throw "Die PS1 IDE laeuft noch aus $Dir. Bitte erst schliessen." }

$inPlace = [IO.Path]::GetFullPath($src).TrimEnd('\') -eq $Dir
if (-not $inPlace) {
  if ((Test-Path $Dir) -and (Test-Path (Join-Path $Dir '.git'))) { throw "$Dir ist ein Git-Arbeitsordner. Bitte einen anderen Zielordner angeben (-Dir)." }
  Write-Host "Kopiere die PS1 IDE nach $Dir ..."
  New-Item -ItemType Directory -Force $Dir | Out-Null
  # node_modules and .tools come along when present (saves the downloads); dist is rebuilt
  $exclude = @('.git', '.update', 'dist', 'toolchain', '.sentry-native') | ForEach-Object { Join-Path $src $_ }
  & robocopy $src $Dir /E /XJ /NFL /NDL /NJH /NJS /NP /R:1 /W:1 /XD @exclude /XF '.ps1ide-version.json' '*.log' | Out-Null
  if ($LASTEXITCODE -ge 8) { throw "Kopieren nach $Dir fehlgeschlagen (robocopy-Code $LASTEXITCODE)." }
  # cmd.exe needs CRLF; an archive may bring LF
  Get-ChildItem $Dir -Filter *.cmd | ForEach-Object {
    $text = [IO.File]::ReadAllText($_.FullName) -replace "`r?`n", "`r`n"
    [IO.File]::WriteAllText($_.FullName, $text)
  }
}
if ($version) {
  # lets the self-update see which commit is installed (and which files belong to it)
  $record = [ordered]@{}
  foreach ($k in 'commit', 'branch', 'date') { $record[$k] = $version.$k }
  $record.installed = (Get-Date).ToUniversalTime().ToString('o')
  $record.files = @(Get-IdeFileList $Dir)
  [IO.File]::WriteAllText((Join-Path $Dir '.ps1ide-version.json'), ($record | ConvertTo-Json -Depth 3))
}
if ($temp) { Remove-Item -Recurse -Force $temp -ErrorAction SilentlyContinue }

# --- 3. Node.js, npm packages, UI ---------------------------------------------------------------
if (-not $NoSetup) {
  Write-Host 'Richte Node.js und die npm-Pakete ein und baue die Oberflaeche ...'
  & cmd.exe /d /c "`"$Dir\start.cmd`" --setup"
  if ($LASTEXITCODE -ne 0) { throw "Einrichtung fehlgeschlagen (start.cmd --setup, Code $LASTEXITCODE)." }
}

# --- 4. shortcuts and the entry under "Apps" ----------------------------------------------------
$electron = Join-Path $Dir 'node_modules\electron\dist\electron.exe'
$icon = Join-Path $Dir 'resources\icon.ico'
function New-IdeShortcut([string]$file) {
  $shell = New-Object -ComObject WScript.Shell
  $lnk = $shell.CreateShortcut($file)
  $lnk.TargetPath = $electron
  $lnk.Arguments = "`"$Dir`""
  $lnk.WorkingDirectory = $Dir
  $lnk.IconLocation = "$icon,0"
  $lnk.Description = 'PS1 IDE - PlayStation-1-Spiele in C schreiben, bauen und testen'
  $lnk.Save()
}
$links = @()
if ($ShortcutDir) {
  New-Item -ItemType Directory -Force $ShortcutDir | Out-Null
  $links += Join-Path $ShortcutDir 'PS1 IDE.lnk'
} else {
  $links += Join-Path ([Environment]::GetFolderPath('Programs')) 'PS1 IDE.lnk'
  if (-not $NoDesktop) { $links += Join-Path ([Environment]::GetFolderPath('Desktop')) 'PS1 IDE.lnk' }
}
foreach ($l in $links) { New-IdeShortcut $l }

if (-not $NoRegister) {
  $sizeKb = [int]((Get-ChildItem -LiteralPath $Dir -Recurse -File -Force -ErrorAction SilentlyContinue | Measure-Object Length -Sum).Sum / 1024)
  New-Item -Force $UninstallKey | Out-Null
  $values = [ordered]@{
    DisplayName = 'PS1 IDE'
    Publisher = 'PS1 IDE'
    DisplayIcon = $icon
    InstallLocation = $Dir
    UninstallString = "powershell.exe -NoProfile -ExecutionPolicy Bypass -File `"$Dir\scripts\uninstall.ps1`""
    URLInfoAbout = "https://github.com/$Repo"
  }
  foreach ($k in $values.Keys) { Set-ItemProperty $UninstallKey $k $values[$k] }
  foreach ($k in 'NoModify', 'NoRepair') { New-ItemProperty $UninstallKey $k -Value 1 -PropertyType DWord -Force | Out-Null }
  New-ItemProperty $UninstallKey 'EstimatedSize' -Value $sizeKb -PropertyType DWord -Force | Out-Null
}

Write-Host ''
Write-Host "PS1 IDE ist installiert: $Dir"
Write-Host 'Start ueber das Startmenue oder den Desktop. Toolchain und Einstellungen liegen in %APPDATA%\PS1IDE.'
if (-not $NoLaunch -and -not $NoSetup) { Start-Process -FilePath $electron -ArgumentList "`"$Dir`"" -WorkingDirectory $Dir }
$global:LASTEXITCODE = 0 # robocopy reports "files copied" as 1
