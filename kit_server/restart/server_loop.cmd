@echo off
:: One server instance that restarts after every match: each start gets one mission of the config (pick_mission.ps1),
:: so the server quits by itself when the match is over. A server that runs for days makes players' game freeze briefly.
:: Usage: server_loop.cmd <color> <title> <port> <config json> [log file] ["extra +cvar args"]
:: Each extra instance needs its own log file, otherwise they all write user\log\Server.log.
:: The extra args go to the server as they are, e.g. "+gs_wait_min_players_timeout_sec 30".
color %~1
title %~2

cd /d "%~dp0"
set "PICK=%CD%\pick_mission.ps1"
cd Bin.Release.Dedicated

set "LOGARG="
if not "%~5"=="" set "LOGARG=-logfile @log@/%~5"

echo =======================================================
echo     Starting %~2...
echo     Port: %~3
echo     Config: %~4
if not "%~5"=="" echo     Log: user\log\%~5
if not "%~6"=="" echo     Extra: %~6
echo =======================================================
echo.

:loop
set "RUNCFG=%~4"
for /f "delims=" %%c in ('powershell -NoProfile -ExecutionPolicy Bypass -File "%PICK%" "%~4"') do set "RUNCFG=%%c"
echo %date% %time%  %RUNCFG%
:: .\ so it also starts when NoDefaultCurrentDirectoryInExePath is set (cmd then skips the current folder)
.\Shatterline_Server.exe +sv_port %~3 --server_config %RUNCFG% --community %LOGARG% %~6

echo.
echo =======================================================
echo     %~2: match over or server stopped (exit code %errorlevel%)
echo     Restarting in 3 seconds... press Ctrl+C or close this window to stop.
echo =======================================================
timeout /t 3
goto loop
