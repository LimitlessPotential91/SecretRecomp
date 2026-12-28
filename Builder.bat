@echo off
cd /d "%~dp0"
if not defined MSYS2_ROOT set "MSYS2_ROOT=C:\msys64"
set "PATH=%MSYS2_ROOT%\clang64\bin;%PATH%;%MSYS2_ROOT%\usr\bin"
python -c "import sys, tkinter; assert sys.version_info >= (3,10)" >nul 2>&1
if errorlevel 1 (
    echo Missing Python 3.10+ with Tkinter. Install Python and Tcl/Tk or use SecretRecompLauncher.exe.
    pause
    exit /b 1
)
python builder.py %*
if errorlevel 1 pause
