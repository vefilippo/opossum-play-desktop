@echo off
rem run-tests.bat state   builds and runs tst_state.cpp
rem run-tests.bat         the same for tst_state.cpp
rem run-tests.bat all     every tst_*.cpp, one after the other
rem
rem Builds with Qt 6.8.3 and Qt 5.15.2 (Windows, MSVC) and runs each build with
rem GPU drawing and with software drawing. The two builds, then the four runs,
rem go at the same time: the sides of a pipe run together and cmd waits for all
rem of them. A step passed only if it left "ok" in its .result file. Each test
rem file has its own build folder, so different ones can run at the same time.
rem A test that shows windows shows real ones, outside every screen (quietwindow.h):
rem with "-platform offscreen" the GPU runs cannot draw.
if "%~1"==":build" goto build
if "%~1"==":run" goto run

setlocal
if /i "%~1"=="all" goto all
set TEST=tst_%~1
if "%~1"=="" set TEST=tst_state
if not exist "%~dp0%TEST%.cpp" (
    echo There is no %TEST%.cpp
    exit /b 1
)
for %%i in ("%~dp0..\..") do set WORKTREE=%%~nxi
for %%i in ("%~dp0.") do set PROJECT=%%~nxi
set SRC=%~dp0
set JOM=%~dp0..\..\scripts\jom.exe
set LIBDIR=%~dp0..\..\libs\windows\lib\x64
set OUT=C:\claude\pheme\.tools\build\%WORKTREE%\%PROJECT%\%TEST%
set QT6=C:\Qt\6.8.3\msvc2022_64\bin
set QT5=C:\claude\pheme\.tools\Qt\5.15.2\msvc2019_64\bin

call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1 || (
    echo vcvars64.bat failed: the Visual Studio 2022 build tools are needed
    exit /b 1
)
for %%q in (qt6 qt5) do if not exist "%OUT%\%%q" mkdir "%OUT%\%%q"
rem Nothing left from an earlier time may count
for %%s in (build-qt6 build-qt5 qt6-gpu qt6-software qt5-gpu qt5-software) do (
    echo no>"%OUT%\%%s.result"
    echo not started>"%OUT%\%%s.log"
)

"%~f0" :build qt6 | "%~f0" :build qt5

set RC=0
for %%q in (qt6 qt5) do findstr /b ok "%OUT%\build-%%q.result" >nul || (
    echo --- %TEST% %%q build FAILED ---
    type "%OUT%\build-%%q.log"
    set RC=1
)
if %RC%==1 exit /b 1

"%~f0" :run qt6 gpu | "%~f0" :run qt6 software | "%~f0" :run qt5 gpu | "%~f0" :run qt5 software

for %%r in (qt6-gpu qt6-software qt5-gpu qt5-software) do (
    echo --- %TEST% %%r ---
    type "%OUT%\%%r.log"
    findstr /b ok "%OUT%\%%r.result" >nul && echo %TEST% %%r PASSED || (echo %TEST% %%r FAILED& set RC=1)
)
exit /b %RC%

:all
set ALLRC=0
for %%t in ("%~dp0tst_*.cpp") do for /f "tokens=1* delims=_" %%a in ("%%~nt") do (
    cmd /c ""%~f0" %%b" || set ALLRC=1
)
exit /b %ALLRC%

:build
if "%2"=="qt6" (set "QTBIN=%QT6%") else (set "QTBIN=%QT5%")
cd /d "%OUT%\%2" || exit /b 1
("%QTBIN%\qmake.exe" "%SRC%." CONFIG+=release TEST=%TEST% && "%JOM%" /nologo release) >"%OUT%\build-%2.log" 2>&1 && echo ok>"%OUT%\build-%2.result"
exit /b

:run
if "%2"=="qt6" (set "QTBIN=%QT6%") else (set "QTBIN=%QT5%")
set "PATH=%QTBIN%;%LIBDIR%;%PATH%"
set QT_QUICK_BACKEND=
if "%3"=="software" set QT_QUICK_BACKEND=software
"%OUT%\%2\release\%TEST%.exe" -o "%OUT%\%2-%3.log,txt" && echo ok>"%OUT%\%2-%3.result"
exit /b
