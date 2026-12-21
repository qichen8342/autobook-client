@echo off
setlocal

rem ===== basic paths =====
set QT_DIR=C:\Qt\6.8.3\msvc2022_64
set BUILD_DIR=%~dp0build_release
set TARGET=AutoBook
set CONFIG=release
set VCPKG_BIN=C:\vcpkg\installed\x64-windows\bin

set EXE_PATH=%BUILD_DIR%\%CONFIG%\%TARGET%.exe
set DIST_DIR=%BUILD_DIR%\%TARGET%_%CONFIG%_dist
set ZIP_PATH=%BUILD_DIR%\%TARGET%_%CONFIG%_dist.zip

echo EXE:  %EXE_PATH%
echo DIST: %DIST_DIR%
echo ZIP:  %ZIP_PATH%
echo.

if not exist "%EXE_PATH%" (
    echo ERROR: exe not found: %EXE_PATH%
    pause
    exit /b 1
)

rem ===== clean dist =====
if exist "%DIST_DIR%" (
    echo remove old dist...
    rmdir /s /q "%DIST_DIR%"
)
mkdir "%DIST_DIR%"

echo copy exe...
copy "%EXE_PATH%" "%DIST_DIR%" >nul
echo copy license (GPLv3)...
copy "%~dp0LICENSE" "%DIST_DIR%\LICENSE.txt" >nul
copy "%~dp0NOTICE.txt" "%DIST_DIR%\NOTICE.txt" >nul
echo copy third-party licences...
xcopy "%~dp0licenses" "%DIST_DIR%\licenses\" /e /i /y >nul

rem ===== run windeployqt =====
echo run windeployqt...
"%QT_DIR%\bin\windeployqt.exe" --%CONFIG% --compiler-runtime --dir "%DIST_DIR%" "%DIST_DIR%\%TARGET%.exe"
echo windeployqt done.
echo.

rem ===== extra dll: openjp2 =====
if exist "%VCPKG_BIN%\openjp2.dll" (
    echo copy openjp2.dll...
    copy "%VCPKG_BIN%\openjp2.dll" "%DIST_DIR%" >nul
) else (
    echo WARNING: openjp2.dll not found in %VCPKG_BIN%
)

rem ===== extra dll: WinSparkle (auto-update) =====
if exist "%BUILD_DIR%\%CONFIG%\WinSparkle.dll" (
    echo copy WinSparkle.dll...
    copy "%BUILD_DIR%\%CONFIG%\WinSparkle.dll" "%DIST_DIR%" >nul
) else (
    echo WARNING: WinSparkle.dll not found next to the built exe
)

rem ===== icons folder (welcome-page carousel backgrounds etc.) =====
if exist "%~dp0icons" (
    echo copy icons\...
    xcopy "%~dp0icons" "%DIST_DIR%\icons\" /e /i /y >nul
) else (
    echo WARNING: icons folder not found next to the .iss/pack script
)

rem The AI assistant runs inside AutoBook.exe (tools/aiavustaja.cpp); the
rem separate Electron autobook-assistant is no longer shipped.

rem ===== unused Qt plugins whose dependencies are not shipped =====
rem (serial-port GPS, Mimer and PostgreSQL drivers: AutoBook uses only SQLite)
del /q "%DIST_DIR%\position\qtposition_nmea.dll" 2>nul
del /q "%DIST_DIR%\sqldrivers\qsqlmimer.dll" 2>nul
del /q "%DIST_DIR%\sqldrivers\qsqlpsql.dll" 2>nul

rem ===== extra dll: MSVC runtime (vcruntime140/vcruntime140_1/msvcp140) =====
rem windeployqt --compiler-runtime does not reliably copy these on this
rem machine, so AutoBook.exe can fail to start with a missing-DLL error on
rem a clean Windows machine that never had the VC++ 2015-2022
rem Redistributable installed. Copied explicitly from the exact MSVC
rem toolchain used to build, so the version always matches.
set MSVC_REDIST_DIR=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Redist\MSVC\14.44.35112\x64\Microsoft.VC143.CRT
if exist "%MSVC_REDIST_DIR%\vcruntime140.dll" (
    echo copy vcruntime140.dll / vcruntime140_1.dll / msvcp140.dll...
    copy "%MSVC_REDIST_DIR%\vcruntime140.dll" "%DIST_DIR%" >nul
    copy "%MSVC_REDIST_DIR%\vcruntime140_1.dll" "%DIST_DIR%" >nul
    copy "%MSVC_REDIST_DIR%\msvcp140.dll" "%DIST_DIR%" >nul
) else (
    echo WARNING: MSVC redist CRT folder not found -- AutoBook.exe may fail
    echo WARNING: to start on a machine without the VC++ Redistributable.
)

rem ===== extra dll: openssl (optional) =====
if exist "%QT_DIR%\bin\libcrypto-3-x64.dll" (
    echo copy libcrypto-3-x64.dll...
    copy "%QT_DIR%\bin\libcrypto-3-x64.dll" "%DIST_DIR%" >nul
)
if exist "%QT_DIR%\bin\libssl-3-x64.dll" (
    echo copy libssl-3-x64.dll...
    copy "%QT_DIR%\bin\libssl-3-x64.dll" "%DIST_DIR%" >nul
)

echo.
rem DirectX shader compiler (windeployqt does not copy it with this SDK layout)
set "DXBIN=C:\Program Files (x86)\Windows Kits\10\bin\10.0.26100.0\x64"
if exist "%DXBIN%\dxcompiler.dll" copy /y "%DXBIN%\dxcompiler.dll" "%DIST_DIR%" >nul
if exist "%DXBIN%\dxil.dll" copy /y "%DXBIN%\dxil.dll" "%DIST_DIR%" >nul

rem ===== slim: drop files end users never need =====
rem vc_redist.x64.exe: runtime DLLs are shipped directly; the installer never runs it.
rem DevTools pak: only for remote Chromium debugging.
rem Translations: keep only the languages AutoBook ships (tr\kitsas_*.qm) + English fallback.
if exist "%DIST_DIR%\vc_redist.x64.exe" del /q "%DIST_DIR%\vc_redist.x64.exe"
if exist "%DIST_DIR%\resources\qtwebengine_devtools_resources.pak" del /q "%DIST_DIR%\resources\qtwebengine_devtools_resources.pak"
powershell -NoLogo -NoProfile -Command "$keep='ar','en','es','et','fa','fi','ru','sv','th','tr','uk','vi','zh'; Get-ChildItem '%DIST_DIR%\translations\qtwebengine_locales\*.pak' | Where-Object { $keep -notcontains ($_.BaseName -split '-')[0] } | Remove-Item; Get-ChildItem '%DIST_DIR%\translations\*.qm' | Where-Object { $l=($_.BaseName -replace '^[a-z]+_',''); $keep -notcontains ($l -split '_')[0] } | Remove-Item"

echo create zip...
if exist "%ZIP_PATH%" del "%ZIP_PATH%"
powershell -NoLogo -NoProfile -Command "Compress-Archive -Path '%DIST_DIR%\*' -DestinationPath '%ZIP_PATH%' -Force"
echo zip created: %ZIP_PATH%

echo.
echo done.
pause

endlocal
