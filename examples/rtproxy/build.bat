@echo off
REM 构建脚本 for RtProxyServer (Windows)

setlocal enabledelayedexpansion

REM 设置颜色
set RED=[91m
set GREEN=[92m
set YELLOW=[93m
set NC=[0m

REM 检查是否安装了CMake
cmake --version >nul 2>&1
if %errorlevel% neq 0 (
    echo %RED%CMake is not installed. Please install CMake first.%NC%
    exit /b 1
)

REM 检查是否安装了jsoncpp
REM 在Windows上，我们假设jsoncpp已经安装在系统中

REM 检查是否安装了muduo
REM 在Windows上，我们假设muduo已经安装在系统中

REM 创建构建目录
set BUILD_DIR=build
if not exist "%BUILD_DIR%" (
    mkdir "%BUILD_DIR%"
    echo %GREEN%Created build directory: %BUILD_DIR%%NC%
)

REM 进入构建目录
cd "%BUILD_DIR%"

REM 生成Visual Studio解决方案
echo %YELLOW%Generating Visual Studio solution...%NC%
cmake -G "Visual Studio 16 2019" -A x64 ..
if %errorlevel% neq 0 (
    echo %RED%Failed to generate Visual Studio solution.%NC%
    exit /b 1
)

REM 编译
echo %YELLOW%Compiling...%NC%
msbuild rtproxy.sln /p:Configuration=Release /m
if %errorlevel% neq 0 (
    echo %RED%Failed to compile.%NC%
    exit /b 1
)

REM 安装
echo %YELLOW%Installing...%NC%
msbuild INSTALL.vcxproj /p:Configuration=Release
if %errorlevel% neq 0 (
    echo %RED%Failed to install.%NC%
    exit /b 1
)

echo %GREEN%Build and install completed successfully.%NC%
echo %GREEN%You can now run: rtproxy.exe%NC%
echo %GREEN%Or run tests: test_rtproxy.exe%NC%

endlocal
