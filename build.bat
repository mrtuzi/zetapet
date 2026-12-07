@echo off
rem Build ZetaPet: pure C + tcc (x86_64). Output: deskpet.exe (+ VERSIONINFO + icon)
rem Requires: tcc.exe. Optional: python + Pillow (only for version block / icon).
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
"%TCC%" -mwindows src\main.c -Isrc -lgdi32 -luser32 -lgdiplus -lshell32 -ladvapi32 -lwinmm -o deskpet.exe
if errorlevel 1 goto fail
echo [OK] deskpet.exe built

rem tcc cannot link .res, so the VERSIONINFO block is appended as a .rsrc
rem section by python. Skip this step when python is unavailable.
where python >nul 2>nul
if errorlevel 1 goto done
python tools\make_version.py >nul
if errorlevel 1 goto done
python tools\make_icon.py >nul 2>nul
python tools\add_version_res.py deskpet.exe
if errorlevel 1 echo [WARN] version resource not added
:done
rem keep build intermediates out of the source tree; src\version.res is regenerated
rem python may still hold the handle for a moment -- wait 1s before deleting
ping -n 2 127.0.0.1 >nul 2>nul
del /q "src\version.res" >nul 2>nul
del /q "deskpet.exe.bak" >nul 2>nul
if exist "src\version.res" echo [WARN] src\version.res left behind, delete it manually
exit /b 0
:fail
echo [FAIL] see messages above
exit /b 1
