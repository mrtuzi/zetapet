@echo off
rem Build ZetaPet: pure C + tcc. Default 64-bit; pass 32 for a 32-bit build.
rem   build.bat         -> deskpet.exe (x86_64)
rem   build.bat 32      -> deskpet.exe (i386)
rem Everything lives in this folder: the compiler is bundled in tools\tcc,
rem so no SDK, no Python, no resource compiler, no downloads.
rem NOTE: this file is intentionally ASCII-only -- cmd.exe reads batch files in the
rem       OEM codepage, so non-ASCII comments break line parsing on some systems.
cd /d "%~dp0"

set "ARCH=64"
if /i "%~1"=="32" set "ARCH=32"
if /i "%~1"=="x86" set "ARCH=32"

rem ---- locate the bundled tcc; TCC env var and PATH still work as fallbacks ----
if not "%TCC%"=="" goto have_tcc
if "%ARCH%"=="32" if exist "tools\tcc\tcc32.exe" set "TCC=tools\tcc\tcc32.exe"
if "%ARCH%"=="64" if exist "tools\tcc\tcc64.exe" set "TCC=tools\tcc\tcc64.exe"
if not "%TCC%"=="" goto have_tcc
for %%i in (tcc.exe) do if not "%%~$PATH:i"=="" set "TCC=%%~$PATH:i"
:have_tcc
if "%TCC%"=="" (
  echo [FAIL] tcc not found. Keep tools\tcc\tcc64.exe in place, or set the TCC env var.
  echo        Upstream: https://bellard.org/tcc/
  exit /b 1
)
echo [arch] %ARCH%
echo [tcc ] %TCC%

rem ---- 1. build the resource injector (also pure C, built by the same tcc) ----
"%TCC%" -o tools\mkres.exe tools\mkres.c
if errorlevel 1 goto fail

rem ---- 2. build the pet ----
"%TCC%" -mwindows src\main.c -Isrc -lgdi32 -luser32 -lgdiplus -lshell32 -ladvapi32 -lwinmm -o deskpet.exe
if errorlevel 1 goto fail
echo [OK] deskpet.exe compiled

rem ---- 3. tcc cannot link .res, so append VERSIONINFO + icon as a .rsrc section ----
tools\mkres.exe deskpet.exe src\deskpet.ico
if errorlevel 1 goto fail
echo [OK] deskpet.exe done

del /q "deskpet.exe.tmp" >nul 2>nul
exit /b 0
:fail
echo [FAIL] see messages above
exit /b 1
