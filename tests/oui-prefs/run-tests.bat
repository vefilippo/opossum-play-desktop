@echo off
rem Builds the tests with Qt 6.8.3 and Qt 5.15.2 (Windows, MSVC) and runs them.
rem The two builds, then the two runs, go at the same time: the sides of a pipe
rem run together and cmd waits for all of them. A step passed only if it left
rem its .ok file. The tests keep their settings in a temporary folder beside
rem the test program.
if "%~1"=="build" goto build
if "%~1"=="run" goto run

setlocal
for %%i in ("%~dp0..\..") do set WORKTREE=%%~nxi
for %%i in ("%~dp0.") do set PROJECT=%%~nxi
set SRC=%~dp0
set JOM=%~dp0..\..\scripts\jom.exe
set LIBDIR=%~dp0..\..\libs\windows\lib\x64
set OUT=C:\claude\pheme\.tools\build\%WORKTREE%\%PROJECT%
set QT6=C:\Qt\6.8.3\msvc2022_64\bin
set QT5=C:\claude\pheme\.tools\Qt\5.15.2\msvc2019_64\bin

call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1 || exit /b 1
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

"%~f0" run qt6 | "%~f0" run qt5

for %%q in (qt6 qt5) do (
    echo --- %%q ---
    type "%OUT%\%%q.log"
    if exist "%OUT%\%%q.ok" (echo %%q PASSED) else (echo %%q FAILED& set RC=1)
)
exit /b %RC%

:build
if "%2"=="qt6" (set "QTBIN=%QT6%") else (set "QTBIN=%QT5%")
cd /d "%OUT%\%2" || exit /b 1
("%QTBIN%\qmake.exe" "%SRC%." CONFIG+=release && "%JOM%" /nologo release) >"%OUT%\build-%2.log" 2>&1 && echo ok>"%OUT%\build-%2.ok"
exit /b

:run
if "%2"=="qt6" (set "QTBIN=%QT6%") else (set "QTBIN=%QT5%")
set "PATH=%QTBIN%;%LIBDIR%;%PATH%"
"%OUT%\%2\release\tst_prefs.exe" -o "%OUT%\%2.log,txt" && echo ok>"%OUT%\%2.ok"
exit /b
