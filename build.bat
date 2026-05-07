@echo off
setlocal enabledelayedexpansion

REM ========================================
REM ETW Consumer Build Script
REM Dynamically locates Visual Studio toolchain
REM Builds both EXE and DLL
REM
REM Usage:
REM   build.bat         - Build EXE and DLL
REM   build.bat clean   - Remove all generated files
REM ========================================

echo ========================================
echo ETW Consumer Build Script
echo ========================================

REM Handle "clean" argument
if /i "%~1"=="clean" goto :clean

REM Clean old build artifacts
if exist etw_consumer.exe del /q etw_consumer.exe
if exist etw_consumer.dll del /q etw_consumer.dll
if exist etw_consumer.lib del /q etw_consumer.lib
if exist etw_consumer.exp del /q etw_consumer.exp
if exist etw_consumer_dll.lib del /q etw_consumer_dll.lib
if exist etw_consumer_dll.exp del /q etw_consumer_dll.exp
if exist *.obj del /q *.obj
if exist *.pdb del /q *.pdb
if exist *.ilk del /q *.ilk

REM ----------------------------------------
REM Step 1: Locate Visual Studio via vswhere
REM ----------------------------------------
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" (
    echo Error: vswhere.exe not found at "%VSWHERE%"
    echo Please install Visual Studio 2017 or later.
    goto :error
)

for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath 2^>nul`) do (
    set "VS_PATH=%%i"
)

if not defined VS_PATH (
    echo Error: Visual Studio with C++ workload not found.
    echo Please install Visual Studio with "Desktop development with C++" workload.
    goto :error
)

echo Found Visual Studio: %VS_PATH%

REM ----------------------------------------
REM Step 2: Setup build environment
REM ----------------------------------------
set "VCVARSALL=%VS_PATH%\VC\Auxiliary\Build\vcvarsall.bat"
if not exist "%VCVARSALL%" (
    echo Error: vcvarsall.bat not found at "%VCVARSALL%"
    goto :error
)

echo Setting up build environment (x64)...
call "%VCVARSALL%" x64 >nul 2>&1
if %ERRORLEVEL% NEQ 0 (
    echo Error: Failed to setup build environment.
    goto :error
)

REM ----------------------------------------
REM Step 3: Build EXE
REM ----------------------------------------
echo.
echo [1/2] Building etw_consumer.exe...
cl /W4 /EHsc etw_consumer.c etw_core.c /link tdh.lib advapi32.lib /out:etw_consumer.exe
if %ERRORLEVEL% NEQ 0 (
    echo EXE build failed!
    goto :error
)
echo [1/2] EXE build successful: etw_consumer.exe

REM ----------------------------------------
REM Step 4: Build DLL
REM ----------------------------------------
echo.
echo [2/2] Building etw_consumer.dll...
cl /W4 /EHsc /LD etw_consumer_dll.c etw_core.c /link tdh.lib advapi32.lib /DEF:etw_consumer.def /out:etw_consumer.dll
if %ERRORLEVEL% NEQ 0 (
    echo DLL build failed!
    goto :error
)
echo [2/2] DLL build successful: etw_consumer.dll

REM Cleanup intermediate files
if exist *.obj del /q *.obj
if exist *.pdb del /q *.pdb
if exist *.ilk del /q *.ilk
if exist etw_consumer.exp del /q etw_consumer.exp
if exist etw_consumer_dll.exp del /q etw_consumer_dll.exp

echo.
echo ========================================
echo Build successful!
echo   EXE: etw_consumer.exe
echo   DLL: etw_consumer.dll
echo   LIB: etw_consumer.lib
echo ========================================
exit /b 0

:error
echo.
echo ========================================
echo Build failed!
echo ========================================
if exist *.obj del /q *.obj
if exist *.pdb del /q *.pdb
if exist *.ilk del /q *.ilk
if exist etw_consumer_dll.exp del /q etw_consumer_dll.exp
exit /b 1

:clean
echo Cleaning all generated files...

REM Binary outputs (EXE)
if exist etw_consumer.exe (del /q etw_consumer.exe && echo   Deleted: etw_consumer.exe)

REM Binary outputs (DLL + import lib + export file)
if exist etw_consumer.dll (del /q etw_consumer.dll && echo   Deleted: etw_consumer.dll)
if exist etw_consumer.lib (del /q etw_consumer.lib && echo   Deleted: etw_consumer.lib)
if exist etw_consumer.exp (del /q etw_consumer.exp && echo   Deleted: etw_consumer.exp)
if exist etw_consumer_dll.lib (del /q etw_consumer_dll.lib && echo   Deleted: etw_consumer_dll.lib)
if exist etw_consumer_dll.exp (del /q etw_consumer_dll.exp && echo   Deleted: etw_consumer_dll.exp)

REM Intermediate files
if exist *.obj (del /q *.obj && echo   Deleted: *.obj)
if exist *.pdb (del /q *.pdb && echo   Deleted: *.pdb)
if exist *.ilk (del /q *.ilk && echo   Deleted: *.ilk)

echo.
echo Clean complete.
echo ========================================
exit /b 0
