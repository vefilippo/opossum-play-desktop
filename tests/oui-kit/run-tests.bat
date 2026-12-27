@echo off
rem Builds the tests with Qt 6.8.3 and Qt 5.15.2 (Windows, MSVC) and runs each
rem build with GPU drawing and with software drawing. The two builds, then the
rem four runs, go at the same time: the sides of a pipe run together and cmd
rem waits for all of them. A step passed only if it left its .ok file.
rem The test windows are real ones, but outside all screens: with
rem "-platform offscreen" the GPU runs cannot draw.
if "%~1"=="build" goto build
if "%~1"=="run" goto run

setlocal
set TESTEXE=tst_kit.exe
for %%i in ("%~dp0..\..") do set WORKTREE=%%~nxi
for %%i in ("%~dp0.") do set PROJECT=%%~nxi
set SRC=%~dp0
set JOM=%~dp0..\..\scripts\jom.exe
set OUT=C:\claude\pheme\.tools\build\%WORKTREE%\%PROJECT%
set QT6=C:\Qt\6.8.3\msvc2022_64\bin
set QT5=C:\claude\pheme\.tools\Qt\5.15.2\msvc2019_64\bin

call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1 || (
    echo vcvars64.bat failed: the Visual Studio 2022 build tools are needed
    exit /b 1
)
for %%q in (qt6 qt5) do if not exist "%OUT%\%%q" mkdir "%OUT%\%%q"
del /q "%OUT%\*.ok" "%OUT%\*.log" 2>nul

"%~f0" build qt6 | "%~f0" build qt5

set RC=0
for %%q in (qt6 qt5) do if not exist "%OUT%\build-%%q.ok" (
    echo --- %%q build FAILED ---
    type "%OUT%\build-%%q.log"
    set RC=1
)
if %RC%==1 exit /b 1

"%~f0" run qt6 gpu | "%~f0" run qt6 software | "%~f0" run qt5 gpu | "%~f0" run qt5 software

for %%r in (qt6-gpu qt6-software qt5-gpu qt5-software) do (
    echo --- %%r ---
    type "%OUT%\%%r.log"
    if exist "%OUT%\%%r.ok" (echo %%r PASSED) else (echo %%r FAILED& set RC=1)
)
exit /b %RC%

:build
if "%2"=="qt6" (set "QTBIN=%QT6%") else (set "QTBIN=%QT5%")
cd /d "%OUT%\%2" || exit /b 1
("%QTBIN%\qmake.exe" "%SRC%." CONFIG+=release && "%JOM%" /nologo release) >"%OUT%\build-%2.log" 2>&1 && echo ok>"%OUT%\build-%2.ok"
exit /b

:run
if "%2"=="qt6" (set "QTBIN=%QT6%") else (set "QTBIN=%QT5%")
set "PATH=%QTBIN%;%PATH%"
set QT_QUICK_BACKEND=
if "%3"=="software" set QT_QUICK_BACKEND=software
"%OUT%\%2\release\%TESTEXE%" -o "%OUT%\%2-%3.log,txt" && echo ok>"%OUT%\%2-%3.ok"
exit /b
