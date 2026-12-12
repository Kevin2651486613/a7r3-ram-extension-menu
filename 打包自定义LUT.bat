@echo off
chcp 65001 >nul
title Sony A7R3 Custom .cube LUT Batch Converter

cd /d "%~dp0"

set "PY="
if exist "%~dp0.venv\Scripts\python.exe" set "PY=%~dp0.venv\Scripts\python.exe"
if not defined PY where python >nul 2>nul && set "PY=python"
if not defined PY where py >nul 2>nul && set "PY=py -3"
if not defined PY (
    echo [!] Python 3.10+ was not found. Install it from https://www.python.org/ and tick "Add to PATH",
    echo     or create a .venv in this folder, then run this script again.
    pause
    exit /b 1
)

if not exist "%~dp0lut_cubes" mkdir "%~dp0lut_cubes"

"%PY%" -c "import importlib.util, sys; sys.exit(0 if importlib.util.find_spec('numpy') else 1)" >nul 2>nul
if errorlevel 1 (
    echo [*] Missing numpy detected. Installing numpy for LUT fitting...
    "%PY%" -m pip install numpy
    if errorlevel 1 (
        echo [!] Failed to install numpy. Please run: pip install numpy
        pause
        exit /b 1
    )
)

"%PY%" "%~dp0tools\cube_to_zplook.py" %*
set "RC=%errorlevel%"
echo.
if not "%RC%"=="0" (
    echo [!] LUT conversion exited with code %RC%.
)
pause
exit /b %RC%
