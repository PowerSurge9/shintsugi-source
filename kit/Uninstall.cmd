@echo off
rem Shintsugi (Shatterline mod) - uninstaller. Double-click it: it removes the mod's files from the game folder
rem (Bin\version.dll, game01\shintsugi.pak, every skin pack game01\shintsugi_skins_*.pak, plus the paks of earlier
rem versions). Your saved progress is kept, and a copy of it is made first in %LOCALAPPDATA%\Shatterline_backups.
rem The game folder can also be given: drop the Shatterline folder onto this file.
setlocal
title Shintsugi (Shatterline mod) - uninstall
echo.
echo   Shintsugi (Shatterline mod) - uninstall
echo   =======================================
echo.
set "GAME=%~1"
if not defined GAME call :find
if not defined GAME (
  echo Shatterline was not found in your Steam libraries.
  echo In Steam: right-click Shatterline, Manage, Browse local files.
  echo Drag that folder into this window and press Enter.
  echo.
  set /p "GAME=Shatterline folder: "
)
if defined GAME set "GAME=%GAME:"=%"
if not defined GAME goto notfound
if "%GAME:~-1%"=="\" set "GAME=%GAME:~0,-1%"
if not exist "%GAME%\Bin\Shatterline.exe" goto notfound

tasklist /fi "imagename eq Shatterline.exe" | find /i "Shatterline.exe" >nul && (
  echo Shatterline is running. Close the game, then run Uninstall.cmd again.
  goto end
)
echo Game folder: "%GAME%"
echo.
call :backup || goto backupfail
for %%F in (shintsugi.pak s9_client_mods.pak s9_client_mods.pak.bak s9_client_mods.pak.old zz_custom.pak zz_custom.pak.old) do (
  if exist "%GAME%\game01\%%F" del /f /q "%GAME%\game01\%%F" && echo Removed game01\%%F
)
rem Skin packs work only with the mod: all of them go, other skin makers' packs too
for %%P in ("%GAME%\game01\shintsugi_skins_*.pak") do (
  del /f /q "%%~fP" && echo Removed skin pack game01\%%~nxP
)
rem Only this mod's version.dll is removed; another mod's one is put back
if exist "%GAME%\Bin\version.dll" (
  findstr /m /c:"Shatterline Offline Profile" "%GAME%\Bin\version.dll" >nul && del /f /q "%GAME%\Bin\version.dll" && echo Removed Bin\version.dll
)
if exist "%GAME%\Bin\version.dll.other" if not exist "%GAME%\Bin\version.dll" (
  move /y "%GAME%\Bin\version.dll.other" "%GAME%\Bin\version.dll" >nul && echo Put back the other mod's Bin\version.dll
)
rem With no Shintsugi pak left, the game's own asset catalog (assetcatalog.pak.orig) is put back
call :catalog || goto catalogfail
echo.
echo Done. The game is back to normal.
echo Your progress is kept in "%LOCALAPPDATA%\Shatterline" (delete that folder to start over).
echo Note: the game without the mod clears the saved looks of your agents when it starts. The copy made above has them.
goto end

:notfound
echo.
echo That is not the Shatterline folder (it must contain Bin\Shatterline.exe).
goto end

:backupfail
echo.
echo Your saves in "%LOCALAPPDATA%\Shatterline" could not be copied, so nothing was changed.
echo Check the free space on that drive and run this file again.
goto end

:catalogfail
echo.
echo The mod is removed, but the game's asset catalog could not be put back (the message above says why).
echo To get it back: in Steam, verify the integrity of the game files.

:end
echo.
pause
exit /b 0

rem Copies the saves (%LOCALAPPDATA%\Shatterline: progress, equipment, settings) into a new dated folder of
rem %LOCALAPPDATA%\Shatterline_backups. Only copies: the saves themselves and older backups are never changed.
rem Left out: downloaded news pictures and files the mod makes anew at each start.
:backup
set "SAVES=%LOCALAPPDATA%\Shatterline"
if not exist "%SAVES%\" exit /b 0
set "STAMP="
for /f %%D in ('powershell -NoProfile -Command "Get-Date -Format yyyy-MM-dd_HHmmss"') do set "STAMP=%%D"
if not defined STAMP exit /b 1
set "BACKUP=%LOCALAPPDATA%\Shatterline_backups\%STAMP%_before_uninstall"
"%SystemRoot%\System32\robocopy.exe" "%SAVES%" "%BACKUP%" /e /r:2 /w:1 /xd generated /xf image_cache_*.savedata >nul
if errorlevel 8 exit /b 1
echo Saved a copy of your progress and equipment: "%BACKUP%"
echo.
exit /b 0

rem Lists the models of the Shintsugi paks still installed in the game's asset catalog; with none left, the
rem game's own catalog is put back (see catalog\UpdateCatalog.ps1)
:catalog
echo.
echo Updating the game's asset catalog (the index the game finds models in), this can take a minute...
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0catalog\UpdateCatalog.ps1" -Game01 "%GAME%\game01"
exit /b %errorlevel%

:find
set "STEAM="
for /f "tokens=2,*" %%A in ('reg query "HKCU\Software\Valve\Steam" /v SteamPath 2^>nul ^| find "SteamPath"') do set "STEAM=%%B"
if not defined STEAM exit /b 0
set "STEAM=%STEAM:/=\%"
call :try "%STEAM%"
if not exist "%STEAM%\steamapps\libraryfolders.vdf" exit /b 0
for /f "tokens=1,*" %%A in ('findstr /c:"\"path\"" "%STEAM%\steamapps\libraryfolders.vdf"') do call :try %%B
exit /b 0

:try
if defined GAME exit /b 0
set "LIB=%~1"
set "LIB=%LIB:\\=\%"
if exist "%LIB%\steamapps\common\Shatterline\Bin\Shatterline.exe" set "GAME=%LIB%\steamapps\common\Shatterline"
exit /b 0
