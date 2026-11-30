@echo off
setlocal
cd /d "%~dp0"
title GhostMix
echo === GhostMix ===

set "PY="
for %%V in (3.12 3.13 3.11 3.10) do (
  if not defined PY (
    py -%%V -c "import sys" >nul 2>&1 && set "PY=py -%%V"
  )
)
if not defined PY (
  python -c "import sys; sys.exit(0 if (3,10) <= sys.version_info[:2] <= (3,13) else 1)" >nul 2>&1 && set "PY=python"
)
if not defined PY goto nopython

if not exist ".venv\Scripts\python.exe" (
  echo First run: setting up GhostMix. This takes a few minutes and only happens once.
  %PY% -m venv .venv
  if errorlevel 1 goto fail
)

if not exist ".venv\installed.txt" (
  ".venv\Scripts\python.exe" -m pip install --upgrade pip
  ".venv\Scripts\python.exe" -m pip install -r requirements.txt
  if errorlevel 1 goto fail
  echo installed> ".venv\installed.txt"
)

".venv\Scripts\python.exe" -m ghostmix.app
pause
exit /b 0

:nopython
echo.
echo Python 3.10 - 3.13 was not found.
echo Install Python 3.12 from python.org. On the first installer screen, TICK "Add python.exe to PATH".
echo Then double-click this file again.
start "" "https://www.python.org/downloads/windows/"
pause
exit /b 1

:fail
echo.
echo Setup failed. Check your internet connection, then delete the .venv folder and try again.
pause
exit /b 1
