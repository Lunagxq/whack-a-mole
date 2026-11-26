@echo off
setlocal
cd /d "%~dp0"

where gcc >nul 2>nul
if errorlevel 1 (
    echo [ERROR] gcc not found in PATH.
    echo Install MinGW-w64 and add its bin folder to PATH, or compile manually:
    echo   gcc main.c mole.c -o whack-a-mole.exe -lgdi32 -luser32 -lkernel32 -mwindows
    exit /b 1
)

echo Compiling main.c mole.c ...
gcc main.c mole.c -o whack-a-mole.exe -lgdi32 -luser32 -lkernel32 -mwindows
if errorlevel 1 (
    echo [ERROR] Build failed.
    exit /b 1
)

echo Done: whack-a-mole.exe
