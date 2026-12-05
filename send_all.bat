@echo off
rem Send one terminal command to every connected board (see send_all.ps1).
rem   send_all.bat set netmode managed
rem   send_all.bat -Ports COM3,COM5 status
rem   send_all.bat -File blocks.txt     (one command or block frequency per line)
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0send_all.ps1" %*
pause
