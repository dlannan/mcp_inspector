@echo off
setlocal EnableDelayedExpansion

call "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat" -arch=x64

set TARGET=mcp_inspector.exe
set DEPLOYDIR=.\bin\
set OUT=.\build

set CONFIG=%~1
if "%CONFIG%"=="" set CONFIG=Release

set BUILDDIR=.\build\%CONFIG%\
if not exist "%OUT%" mkdir "%OUT%"

cmake -B build
cmake --build build --config %CONFIG%

xcopy %BUILDDIR%mcp_inspector.exe %DEPLOYDIR%mcp_inspector.exe /Y

echo.
echo Built:
echo   %DEPLOYDIR%\%TARGET%
echo.

endlocal
exit