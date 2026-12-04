@echo off
rem Shintsugi EGS - collects the mod's and the game's logs (and the saved equipment) into logs\<PC name>\<date_time>
rem next to this file, for a bug report: zip that folder and send it, or leave it where the mod's developer can read it.
title Shintsugi EGS - collect logs
setlocal
for /f %%T in ('powershell -NoProfile -Command "Get-Date -Format yyyy-MM-dd_HHmm"') do set "STAMP=%%T"
set "OUT=%~dp0logs\%COMPUTERNAME%\%STAMP%"
mkdir "%OUT%" 2>nul
set "MOD=%LOCALAPPDATA%\Shatterline\EGS"
set "GAME=%USERPROFILE%\Saved Games\Shatterline\EGS\game\user\log"
for %%F in (egs_mod.log offline_profile.json) do if exist "%MOD%\%%F" copy /y "%MOD%\%%F" "%OUT%\" >nul && echo Copied %%F
for %%F in ("%MOD%\game\selected_items.savedata*" "%MOD%\game\last_player_preset.savedata" "%MOD%\game\recent_equipment.savedata") do if exist "%%~fF" copy /y "%%~fF" "%OUT%\" >nul && echo Copied %%~nxF
for %%F in ("%GAME%\Game*.log") do copy /y "%%~fF" "%OUT%\" >nul && echo Copied %%~nxF
rem the game's backups of earlier logs: the newest 5
if exist "%GAME%\LogBackups\" (
  mkdir "%OUT%\LogBackups" 2>nul
  powershell -NoProfile -Command "Get-ChildItem -LiteralPath '%GAME%\LogBackups' -File | Sort-Object LastWriteTime -Descending | Select-Object -First 5 | Copy-Item -Destination '%OUT%\LogBackups'"
  echo Copied the newest earlier logs
)
if exist "%~dp0install.log" copy /y "%~dp0install.log" "%OUT%\" >nul
echo.
echo Logs collected in "%OUT%"
echo.
pause
