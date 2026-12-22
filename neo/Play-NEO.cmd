@echo off
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0coop\launch-neo.ps1" %*
pause
