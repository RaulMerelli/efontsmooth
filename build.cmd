@echo off
setlocal
pushd "%~dp0"
if errorlevel 1 exit /b 1
set "WATCOM=%CD%\toolchain\watcom"
set "INCLUDE="
if not exist "%WATCOM%\binnt\wmake.exe" (
    echo Missing bundled Open Watcom Make.
    popd
    exit /b 1
)
if /i "%~1"=="ifi" (
    "%WATCOM%\binnt\wmake.exe" -h -r -m -a -f build\ifi.mak ifi
) else (
    "%WATCOM%\binnt\wmake.exe" -h -r -m -a -f Makefile %*
)
set "buildExitCode=%errorlevel%"
popd
exit /b %buildExitCode%
