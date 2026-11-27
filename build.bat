@echo off
setlocal
cd /d "%~dp0"

where gcc >nul 2>nul
if errorlevel 1 (
    echo [ERROR] gcc not found in PATH.
    echo Install MinGW-w64 and add its bin folder to PATH, then run this again.
    exit /b 1
)

echo [1/4] snake
pushd "games\snake"
gcc snake.c -o snake.exe -lgdi32 -luser32 -lkernel32 -mwindows
if errorlevel 1 ( echo [FAIL] snake & popd & exit /b 1 )
popd

echo [2/4] breakout
pushd "games\breakout"
gcc breakout.c -o breakout.exe -lgdi32 -luser32 -lkernel32 -mwindows
if errorlevel 1 ( echo [FAIL] breakout & popd & exit /b 1 )
popd

echo [3/4] game2048
pushd "games\game2048"
gcc game2048.c -o game2048.exe -lgdi32 -luser32 -lkernel32 -mwindows
if errorlevel 1 ( echo [FAIL] game2048 & popd & exit /b 1 )
popd

echo [4/4] whack-a-mole
pushd "games\whack-a-mole"
gcc main.c mole.c -o whack-a-mole.exe -lgdi32 -luser32 -lkernel32 -mwindows
if errorlevel 1 ( echo [FAIL] whack-a-mole & popd & exit /b 1 )
popd

echo.
echo All done. Run any of:
echo   games\snake\snake.exe
echo   games\breakout\breakout.exe
echo   games\game2048\game2048.exe
echo   games\whack-a-mole\whack-a-mole.exe
