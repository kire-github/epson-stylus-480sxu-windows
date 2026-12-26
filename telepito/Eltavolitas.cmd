@echo off
setlocal

rem Started from inside the ZIP file, the other files are missing.
if exist "%~dp0eltavolitas.ps1" goto complete
chcp 65001 >nul
echo Előbb csomagold ki a teljes ZIP fájlt egy mappába, és onnan indítsd.
pause
exit /b

:complete

rem Without administrator rights: start again and ask for them. The double quotes allow any folder name.
set "SELF=%~f0"
net session >nul 2>&1
if errorlevel 1 (
    powershell -NoProfile -Command "$q = [string][char]34 * 2; Start-Process -Verb RunAs -FilePath cmd.exe -ArgumentList ('/c ' + $q + $env:SELF + $q)"
    exit /b
)

set SCRIPT=eltavolitas.ps1

rem Windows 7 is version 6.1.
ver | findstr /r /c:" 6\.1\." >nul
if not errorlevel 1 set SCRIPT=eltavolitas-win7.ps1

powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0%SCRIPT%"
pause
