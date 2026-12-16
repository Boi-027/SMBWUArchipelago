@echo off
rem Builds the game with the Archipelago client and gives the world to Archipelago.
cd /d "%~dp0"
if not exist "..\tools\python\python.exe" (
  echo Put this folder next to NSMBU.exe, inside the New Super Mario Bros. U Recompiled folder, and try again.
  pause
  exit /b 1
)
"..\tools\python\python.exe" "patch\build_game.py"
if errorlevel 1 (
  echo.
  echo The build did not finish. The reason is above, and in data\archipelago-build.log.
  pause
  exit /b 1
)
if exist "%ProgramData%\Archipelago\custom_worlds" (
  copy /y "nsmbu.apworld" "%ProgramData%\Archipelago\custom_worlds\" >nul && echo Added nsmbu.apworld to Archipelago.
) else (
  echo To generate seeds, open nsmbu.apworld with Archipelago.
)
echo Done. Start NSMBU.exe, then choose Archipelago on the main menu.
pause
