@echo off
setlocal
cd /d "%~dp0"

where cl.exe >nul 2>&1
if errorlevel 1 goto check_mingw
where rc.exe >nul 2>&1
if errorlevel 1 goto check_mingw
goto build_msvc

:check_mingw
where g++.exe >nul 2>&1
if errorlevel 1 goto no_compiler
where windres.exe >nul 2>&1
if errorlevel 1 goto no_compiler
goto build_mingw

:build_msvc
echo Building with MSVC...
rc.exe /nologo /fo "MohaaResources.res" "Resource.rc"
if errorlevel 1 goto build_failed
rc.exe /nologo /fo "Elevation.res" "Elevation.rc"
if errorlevel 1 goto build_failed
cl.exe /nologo /EHsc /std:c++17 /Fe:"MohaaResolutionUtil.exe" main.cpp "MohaaResources.res" "Elevation.res" /link user32.lib gdi32.lib shell32.lib ole32.lib advapi32.lib /MANIFEST:NO
if errorlevel 1 goto build_failed
goto build_succeeded

:build_mingw
echo Building with MinGW...
windres "Resource.rc" -O coff -o "MohaaResources.o"
if errorlevel 1 goto build_failed
windres "Elevation.rc" -O coff -o "Elevation.o"
if errorlevel 1 goto build_failed
g++.exe -std=c++17 -o "MohaaResolutionUtil.exe" main.cpp "MohaaResources.o" "Elevation.o" -luser32 -lgdi32 -lshell32 -lole32 -ladvapi32 -mwindows
if errorlevel 1 goto build_failed
goto build_succeeded

:build_succeeded
echo Build succeeded: "%~dp0MohaaResolutionUtil.exe"
exit /b 0

:no_compiler
echo No supported compiler found.
echo Use an MSVC developer environment with cl.exe and rc.exe, or install MinGW with g++.exe and windres.exe on PATH.
exit /b 1

:build_failed
echo Build failed.
exit /b 1
