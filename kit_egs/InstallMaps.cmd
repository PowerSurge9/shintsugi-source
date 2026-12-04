@echo off
rem Shintsugi EGS - installs the PvP map pack into the Epic Games version of Shatterline (it ships without PvP maps).
rem The map pack = the pvp folder (game01\levels\pvp of the Steam version or an older Epic copy), or a .zip with it:
rem drop it onto this file, drag it into the window, or put it next to this file. See README.txt, "PvP maps".
title Shintsugi EGS - install the PvP maps
echo.
echo   Shintsugi EGS - install the PvP maps
echo   ====================================
echo.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\egs_kit.ps1" -Mode Maps -From "%~1"
echo.
pause
