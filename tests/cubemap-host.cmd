@echo off
setlocal
cd /d "%~dp0.."
where cl >nul 2>nul
if errorlevel 1 (
    echo Run this test in an x64 Native Tools Command Prompt for Visual Studio.
    exit /b 1
)
if not exist build (
    mkdir build
)
cl /nologo /std:c++17 /O2 /EHsc tests\cubemap.cpp /Fe:build\cubemap-tests.exe /Fo:build\cubemap-tests.obj /link /STACK:4194304
if errorlevel 1 (
    exit /b 1
)
build\cubemap-tests.exe
exit /b %errorlevel%
