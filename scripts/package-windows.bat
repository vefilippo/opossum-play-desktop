@echo off
rem Builds the two Windows downloads on this PC: the portable zip and the installer (x64 only).
rem     scripts\package-windows.bat
rem Needs Qt 6.8, the Visual Studio 2022 build tools and a .NET SDK. Set these when they are elsewhere:
rem     QT_BIN      default C:\Qt\6.8.3\msvc2022_64\bin
rem     DOTNET_DIR  the folder of dotnet.exe; default: the one on PATH
rem The files go to build\packages.
setlocal enableDelayedExpansion
cd /d "%~dp0.."
if not defined QT_BIN set QT_BIN=C:\Qt\6.8.3\msvc2022_64\bin
if defined DOTNET_DIR set "PATH=%DOTNET_DIR%;%PATH%"
set "PATH=%QT_BIN%;%PATH%"
set MSBUILD_CMD=dotnet msbuild
set DOTNET_CLI_TELEMETRY_OPTOUT=1
set /p VERSION=<app\version.txt

rem An installer must be newer than every released one
git rev-parse -q --verify "refs/tags/v%VERSION%" >nul 2>&1 && set PORTABLE_ONLY=1

call scripts\build-artemis-arch.bat release || exit /b 1
if not exist build\packages mkdir build\packages
copy /y build\installer-x64-release\OpossumPlayPortable-x64-%VERSION%.zip build\packages\OpossumPlay-%VERSION%-windows-x64-portable.zip || exit /b 1
if defined PORTABLE_ONLY (
    echo Version %VERSION% is already released: no installer. Raise app\version.txt first.
    exit /b 0
)
rem An older arm64 build must not end up in this installer
if exist build\build-arm64-release\Artemis.msi (
    echo Remove build\build-arm64-release first: this script makes an x64 installer
    exit /b 1
)
call scripts\generate-artemis-bundle.bat release || exit /b 1

copy /y build\installer-release\OpossumPlaySetup-%VERSION%.exe build\packages\OpossumPlay-%VERSION%-windows-setup.exe || exit /b 1
echo Done: build\packages
