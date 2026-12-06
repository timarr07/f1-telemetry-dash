@echo off
rem Builds the PC preview and the fake game sender with GCC (MinGW-w64).
rem Usage:  build.bat   (works from any folder)

rem Work relative to this script's folder, wherever it is called from.
cd /d "%~dp0"
if not exist build mkdir build

gcc -std=c11 -Wall -Wextra -O2 -o build\telemetry_dash.exe pc\main.c src\dash.c -lws2_32 || exit /b 1
gcc -std=c11 -Wall -Wextra -O2 -o build\fake_game.exe tools\fake_game.c src\sim.c -lws2_32 -lwinmm -lm || exit /b 1
gcc -std=c11 -Wall -Wextra -O2 -o build\test_dash.exe tests\test_dash.c src\dash.c || exit /b 1

echo Built build\telemetry_dash.exe, build\fake_game.exe and build\test_dash.exe
echo.
echo Running tests...
build\test_dash.exe || exit /b 1
