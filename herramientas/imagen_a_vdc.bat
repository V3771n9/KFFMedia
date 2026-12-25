@echo off
if "%~1"=="" (
  echo Drag a PNG or JPEG onto this batch file.
  pause
  exit /b 1
)
python "%~dp0imagen_a_vdc.py" "%~1" "%~dpn1.vdc"
if errorlevel 1 echo Install Pillow with python -m pip install pillow
pause
