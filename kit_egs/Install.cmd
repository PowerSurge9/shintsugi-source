@echo off
rem Shintsugi EGS (Shatterline mod for the Epic Games version) - install. Double-click it: it finds Shatterline in the
rem Epic Games Launcher (any install folder) and installs the mod; see README.txt. The folder can also be given:
rem drop the Shatterline folder onto this file, or   Install.cmd "X:\...\Shatterline"
title Shintsugi EGS - install
echo.
echo   Shintsugi EGS (Shatterline mod, Epic Games version) - install
echo   ==========================================================
echo.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\egs_kit.ps1" -Mode Install -Game "%~1"
echo.
pause
