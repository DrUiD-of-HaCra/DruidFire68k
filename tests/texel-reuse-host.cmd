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
python tests\prepare-texel-reuse.py
if errorlevel 1 (
    exit /b 1
)
cl /nologo /std:c++17 /O2 /EHsc /DHOST_TEST tests\texel_reuse.cpp /Fe:build\texel-reuse\host.exe /Fo:build\texel-reuse\host.obj /link /STACK:4194304
if errorlevel 1 (
    exit /b 1
)
build\texel-reuse\host.exe
exit /b %errorlevel%
