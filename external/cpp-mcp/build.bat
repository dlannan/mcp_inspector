@echo off
setlocal EnableDelayedExpansion

call "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat" -arch=x64

set TARGET=mcp_library.dll
set DEPLOYDIR=.\lib\
set MCP_INSPECTOR_DIR=..\..\bin\
set OUT=.\build

set CONFIG=%~1
if "%CONFIG%"=="" set CONFIG=Release

set BUILDDIR=.\build\library\%CONFIG%\
if not exist "%OUT%" mkdir "%OUT%"

cmake -B build
cmake --build build --config %CONFIG%

xcopy %BUILDDIR%mcp_library.dll %DEPLOYDIR%mcp_library.dll /-I /Y
xcopy %BUILDDIR%mcp_library.lib %DEPLOYDIR%mcp_library.lib /-I /Y

xcopy %BUILDDIR%mcp_library.dll %MCP_INSPECTOR_DIR%mcp_library.dll /-I /Y

echo.
echo Built:
echo   %DEPLOYDIR%\%TARGET%
echo.

endlocal
exit