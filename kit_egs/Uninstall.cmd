@echo off
rem Shintsugi EGS (Shatterline mod for the Epic Games version) - uninstall. Double-click it: it finds Shatterline in the
rem Epic Games Launcher (any install folder) and uninstalls the mod; see README.txt. The folder can also be given:
rem drop the Shatterline folder onto this file, or   Uninstall.cmd "X:\...\Shatterline"
title Shintsugi EGS - uninstall
echo.
echo   Shintsugi EGS (Shatterline mod, Epic Games version) - uninstall
echo   ==========================================================
echo.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\egs_kit.ps1" -Mode Uninstall -Game "%~1"
echo.
pause
