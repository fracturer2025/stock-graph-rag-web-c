@echo off
chcp 65001 >nul
cd /d "%~dp0"
set "VCVARS="
for /f "delims=" %%P in ('dir /b /s "C:\Program Files*\Microsoft Visual Studio\vcvars64.bat" 2^>nul') do set "VCVARS=%%P"
if "%VCVARS%"=="" (
    echo [ERROR] MSVC vcvars64.bat not found.
    pause
    exit /b 1
)
call "%VCVARS%" >nul
cl.exe /nologo /W3 /O2 /utf-8 /TC unified_server.c stock_data.c stock_algos.c kg_qa_core.c /Fe:stock_web_system.exe /link /STACK:16777216
del /q *.obj >nul 2>&1
if errorlevel 1 (
    echo [ERROR] Compile failed.
    pause
    exit /b 1
)
echo [OK] stock_web_system.exe built successfully!
pause
