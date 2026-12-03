@echo off
rem Send one terminal command to every connected board (see send_all.ps1).
rem   send_all.bat set netmode managed
rem   send_all.bat -Ports COM3,COM5 status
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0send_all.ps1" %*
pause
