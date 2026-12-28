@echo off
cd /d "%~dp0"
python builder.py %*
if errorlevel 1 pause
