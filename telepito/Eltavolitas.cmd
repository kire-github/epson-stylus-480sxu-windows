@echo off
setlocal

rem Without administrator rights: start again and ask for them.
net session >nul 2>&1
if errorlevel 1 (
    powershell -NoProfile -Command "Start-Process -Verb RunAs -FilePath '%~f0'"
    exit /b
)

set SCRIPT=eltavolitas.ps1

rem Windows 7 is version 6.1.
ver | findstr /r /c:" 6\.1\." >nul
if not errorlevel 1 set SCRIPT=eltavolitas-win7.ps1

powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0%SCRIPT%"
pause
