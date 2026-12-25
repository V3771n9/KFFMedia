@echo off
setlocal
if not defined MSYS2_BASH set "MSYS2_BASH=C:\msys64\usr\bin\bash.exe"
if not exist "%MSYS2_BASH%" (
  echo Set MSYS2_BASH to the path of MSYS2 bash.exe.
  exit /b 1
)
set "CHERE_INVOKING=1"
pushd "%~dp0" || exit /b 1
"%MSYS2_BASH%" -lc "bash ./kff_build.sh"
set "build_rc=%errorlevel%"
popd
exit /b %build_rc%
