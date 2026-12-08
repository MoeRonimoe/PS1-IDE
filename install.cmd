@echo off
rem Installiert die PS1 IDE fuer den aktuellen Benutzer: nach %LOCALAPPDATA%\Programs\PS1 IDE,
rem mit Verknuepfungen im Startmenue und auf dem Desktop und einem Eintrag unter "Apps".
rem Ohne Installation laeuft die IDE auch direkt aus diesem Ordner: start.cmd
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\install.ps1" %*
if errorlevel 1 (
  echo.
  echo Die Installation ist fehlgeschlagen.
  pause
  exit /b 1
)
