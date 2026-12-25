@echo off
setlocal
if "%~1"=="" (
  echo Drag images or folders onto this batch file.
  pause
  exit /b 1
)
python "%~dp0convertir_lote.py" --interactive %*
set "RC=%ERRORLEVEL%"
if not "%RC%"=="0" echo Check Python, Pillow and NumPy: python -m pip install pillow numpy
pause
exit /b %RC%
