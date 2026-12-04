@echo off
rem Starts the OpenPMR app: runs start-windows.ps1 beside this file.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0start-windows.ps1"
if errorlevel 1 pause
