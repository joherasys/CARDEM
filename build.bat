@echo off
rem build.bat        builds CARDEM.exe
rem build.bat test   builds and runs the tests; add rules, bots, tournaments,
rem                  blackjack or soak to run one part
setlocal
cd /d "%~dp0"
where gcc >nul 2>nul || set "PATH=%USERPROFILE%\w64devkit\bin;%PATH%"
where gcc >nul 2>nul || (echo GCC not found. Get w64devkit from https://github.com/skeeto/w64devkit & exit /b 1)
set "F=-std=c17 -O2 -Wall -Wextra -static"
set "RULES=src\cards.c src\holdem.c src\bot.c src\blackjack.c"
set "GAME=src\app.c src\ui.c src\poker.c src\bjtable.c src\cast.c src\sound.c src\art.c src\gfx.c %RULES%"
set "LIBS=-lgdi32 -luser32 -lbcrypt -lwinmm"
if not exist build mkdir build
if /i "%~1"=="test" (
  gcc %F% tests\test.c %RULES% -o build\test.exe -lbcrypt || exit /b 1
  gcc %F% tests\play.c %GAME% -DCARDEM_CHECK -o build\play.exe %LIBS% || exit /b 1
  if /i "%~2"=="soak" goto soak
  build\test.exe %~2 || exit /b 1
  if "%~2"=="" goto soak
  exit /b 0
)
if not exist assets\cardem.ico (
  gcc %F% tools\mkicon.c src\art.c src\gfx.c src\cards.c -o build\mkicon.exe %LIBS% || exit /b 1
  build\mkicon.exe assets\cardem.ico || exit /b 1
)
windres -Isrc src\app.rc -O coff -o build\app.o || exit /b 1
gcc %F% -s -municode -mwindows src\main.c %GAME% build\app.o -o CARDEM.exe %LIBS% -ldwmapi -lshell32 -lole32 || exit /b 1
echo Built CARDEM.exe
exit /b 0
:soak
build\play.exe soak 12000 1
