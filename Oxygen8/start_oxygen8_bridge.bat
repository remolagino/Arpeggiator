@echo off
setlocal
title Oxygen 8 USB-to-MIDI Bridge
cd /d "%~dp0"

if exist ".venv\Scripts\python.exe" (
    set "PYTHON_EXE=.venv\Scripts\python.exe"
) else (
    set "PYTHON_EXE=python"
)

echo Starting Oxygen 8 USB-to-MIDI Bridge...
"%PYTHON_EXE%" bridge.py %*

if errorlevel 1 (
    echo.
    echo Bridge stopped with an error. Make sure loopMIDI is running.
    pause
)
endlocal
