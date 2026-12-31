@echo off
setlocal
if not exist "dist\efontsm.dll" exit /b 1
for %%F in (INSTALL.CMD UNINSTALL.CMD EFSSETUP.CMD LICENSE THIRD-PARTY-NOTICES.md) do (
    copy /y "%%F" "dist\%%F" >nul
    if errorlevel 1 exit /b 1
)
xcopy "licenses\*" "dist\licenses\" /E /I /Y >nul
if errorlevel 1 exit /b 1
if not defined GITHUB_ACTIONS (
    xcopy "library\font-engine\fontengine\reader\eot_mtx\*" "dist\source\eot_mtx\" /E /I /Y >nul
    if errorlevel 1 exit /b 1
)
copy /y "docs\INSTALL.md" "dist\README.TXT" >nul || exit /b 1
copy /y "docs\IFI.md" "dist\IFI.md" >nul || exit /b 1
type nul > "_build\dist-sums.txt"
for %%F in (efontsm.dll efontifi.dll) do if exist "dist\%%F" (
    call :digest %%F
    if errorlevel 1 exit /b 1
)
copy /y "_build\dist-sums.txt" "dist\SHA256SUMS" >nul || exit /b 1
exit /b 0

:digest
certutil -hashfile "dist\%1" SHA256 > "_build\hash.txt" || exit /b 1
set "digest="
for /f "skip=1 tokens=*" %%H in (_build\hash.txt) do if not defined digest set "digest=%%H"
set "digest=%digest: =%"
if not defined digest exit /b 1
>>"_build\dist-sums.txt" echo %digest%  %1
exit /b 0
