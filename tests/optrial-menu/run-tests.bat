@echo off
rem Builds and runs the trial menu tests (Windows, Qt 6.8.3 MSVC), with the GPU and with software drawing.
rem Test names can be given as arguments. Pictures of the menu are saved in %TEMP%\pheme-optrial-menu.
setlocal
set SRC=%~dp0
set REPO=%~dp0..\..
set OUT=%TEMP%\pheme-optrial-menu
set QTBIN=C:\Qt\6.8.3\msvc2022_64\bin

call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
if not exist "%OUT%" mkdir "%OUT%"
pushd "%OUT%"
"%QTBIN%\qmake.exe" "%SRC%optrial-menu.pro" CONFIG+=release || (popd & exit /b 1)
"%REPO%\scripts\jom.exe" /nologo || (popd & exit /b 1)
set PATH=%QTBIN%;%REPO%\libs\windows\lib\x64;%PATH%
if not defined OPTRIAL_FONTS set OPTRIAL_FONTS=%REPO%\app\res\fonts
rem One after the other: both runs open windows that take the focus
set QT_QUICK_BACKEND=
release\tst_menu.exe -o "%OUT%\results-gpu.txt,txt" %*
set RC=%ERRORLEVEL%
type "%OUT%\results-gpu.txt"
set QT_QUICK_BACKEND=software
release\tst_menu.exe -o "%OUT%\results-software.txt,txt" %*
if not "%ERRORLEVEL%"=="0" set RC=%ERRORLEVEL%
type "%OUT%\results-software.txt"
popd
exit /b %RC%
