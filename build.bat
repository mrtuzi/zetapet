@echo off
rem Build ZetaPet: pure C + tcc (x86_64). Output: deskpet.exe
rem Requires: tcc.exe only. No Python, no .res compiler, no SDK.
rem NOTE: this file is intentionally ASCII-only -- cmd.exe reads batch files in the
rem       OEM codepage, so non-ASCII comments break line parsing on some systems.
cd /d "%~dp0"

rem ---- locate tcc: TCC env var -> known local path -> PATH ----
if not "%TCC%"=="" goto have_tcc
if exist "D:\JSIde\tools\tcc.exe" set "TCC=D:\JSIde\tools\tcc.exe" & goto have_tcc
for %%i in (tcc.exe) do if not "%%~$PATH:i"=="" set "TCC=%%~$PATH:i"
:have_tcc
if "%TCC%"=="" (
  echo [FAIL] tcc.exe not found.
  echo        Set the TCC environment variable to tcc.exe, or put it in PATH.
  echo        Get it from https://bellard.org/tcc/
  exit /b 1
)
echo [tcc] "%TCC%"

rem ---- 1. build the resource injector (also pure C, built by the same tcc) ----
if not exist tools mkdir tools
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
