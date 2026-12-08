@echo off
rem Startet die PS1 IDE aus dem Quellordner.
rem  - nutzt die portable Node in .tools\node, sonst Node.js aus dem PATH (ab Version 18);
rem    fehlt beides, wird eine portable Node nach .tools\node geladen (scripts\get-node.ps1)
rem  - installiert fehlende npm-Abhaengigkeiten und baut die Oberflaeche
rem Nach einem Update ruft die IDE "start.cmd --after-update <pid> [--install]" auf:
rem dann wird gewartet, bis die alte IDE beendet ist.
setlocal
cd /d "%~dp0"

if /i "%~1"=="--after-update" (
  echo PS1 IDE: Update wird abgeschlossen ...
  powershell -NoProfile -ExecutionPolicy Bypass -Command "Wait-Process -Id %~2 -Timeout 60 -ErrorAction SilentlyContinue; Start-Sleep -Seconds 2"
)

if exist ".tools\node\node.exe" set "PATH=%~dp0.tools\node;%PATH%"
node -e "process.exit(Number(process.versions.node.split('.')[0]) >= 18 ? 0 : 1)" >nul 2>&1
if errorlevel 1 (
  echo Node.js ab Version 18 fehlt - lade eine portable Version nach .tools\node ...
  powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\get-node.ps1" || (pause & exit /b 1)
  set "PATH=%~dp0.tools\node;%PATH%"
)

if not exist "node_modules\electron\dist\electron.exe" set "NEED_INSTALL=1"
if /i "%~3"=="--install" set "NEED_INSTALL=1"
if defined NEED_INSTALL (
  echo Installiere npm-Abhaengigkeiten ...
  call npm install --no-audit --no-fund || (pause & exit /b 1)
)

node scripts\build-renderer.mjs || (pause & exit /b 1)
rem "start.cmd --setup" (Installer): nur einrichten, nicht starten
if /i "%~1"=="--setup" exit /b 0
start "" "node_modules\electron\dist\electron.exe" .
