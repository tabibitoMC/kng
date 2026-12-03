@echo off
cd /d "%~dp0"
wsl.exe env VIRU_DEBIAN=1 bash tools/build-iso.sh
pause
