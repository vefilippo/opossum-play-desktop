@echo off
setlocal
set OUT=%TEMP%\pheme-filestrial
set QTBIN=C:\Qt\6.8.3\msvc2022_64\bin
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
if not exist "%OUT%" mkdir "%OUT%"
pushd "%OUT%"
"%QTBIN%\qmake.exe" "%~dp0filestrial.pro" CONFIG+=release || exit /b 1
"%~dp0..\..\scripts\jom.exe" /nologo -j 6 || exit /b 1
popd
