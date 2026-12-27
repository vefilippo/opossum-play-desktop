@echo off
rem Builds the Opossum trial kit tests (Windows, Qt 6.8.3 MSVC) and runs them
rem with GPU drawing and with software drawing. Screenshots land in %OUT%.
setlocal
set SRC=%~dp0
set REPO=%~dp0..\..
set OUT=%TEMP%\pheme-optrial-kit
set QTBIN=C:\Qt\6.8.3\msvc2022_64\bin

call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
if not exist "%OUT%" mkdir "%OUT%"
pushd "%OUT%"
"%QTBIN%\qmake.exe" "%SRC%optrial-kit.pro" CONFIG+=release || (popd & exit /b 1)
"%REPO%\scripts\jom.exe" /nologo || (popd & exit /b 1)
set PATH=%QTBIN%;%PATH%
set RC=0
set QT_QUICK_BACKEND=
call :run gpu
set QT_QUICK_BACKEND=software
call :run software
popd
exit /b %RC%

:run
echo --- %1 drawing ---
if exist "%OUT%\results-%1.txt" del "%OUT%\results-%1.txt"
release\tst_kit.exe -o "%OUT%\results-%1.txt,txt" || set RC=1
type "%OUT%\results-%1.txt"
exit /b 0
