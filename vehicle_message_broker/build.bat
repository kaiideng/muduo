@echo off
setlocal enabledelayedexpansion

REM 项目名称
set PROJECT_NAME=VehicleMessageBroker

REM 编译器设置
set CXX=cl.exe
set CXXFLAGS=/std:c++11 /W4 /WX /EHsc /MD /D_WIN32_WINNT=0x0601

REM 库路径设置
set MUDUO_INCLUDE=d:\trae_project_04\muduo\include
set MUDUO_LIB=d:\trae_project_04\muduo\build\Release
set BOOST_INCLUDE=C:\boost\include\boost-1_81
set BOOST_LIB=C:\boost\lib
set ZLIB_INCLUDE=C:\zlib\include
set ZLIB_LIB=C:\zlib\lib
set PROTOBUF_INCLUDE=C:\protobuf\include
set PROTOBUF_LIB=C:\protobuf\lib
set JSONCPP_INCLUDE=C:\jsoncpp\include
set JSONCPP_LIB=C:\jsoncpp\lib

REM 源文件
set SOURCES=src\VehicleMessageBroker.cc src\main.cc

REM 头文件路径
set INCLUDES=/Iinclude /I%MUDUO_INCLUDE% /I%BOOST_INCLUDE% /I%ZLIB_INCLUDE% /I%PROTOBUF_INCLUDE% /I%JSONCPP_INCLUDE%

REM 库文件
set LIBS=%MUDUO_LIB%\muduo_net.lib %MUDUO_LIB%\muduo_base.lib %BOOST_LIB%\boost_system.lib %BOOST_LIB%\boost_filesystem.lib %ZLIB_LIB%\zlib.lib %PROTOBUF_LIB%\libprotobuf.lib %JSONCPP_LIB%\jsoncpp.lib ws2_32.lib wsock32.lib

REM 输出目录
set OUTPUT_DIR=build
set EXECUTABLE=%OUTPUT_DIR%\%PROJECT_NAME%.exe

REM 创建输出目录
if not exist "%OUTPUT_DIR%" mkdir "%OUTPUT_DIR%"

REM 编译源文件
set OBJS=
for %%f in (%SOURCES%) do (
    set OBJ=%%~nf.obj
    set OBJS=!OBJS! !OBJ!
    echo Compiling %%f...
    %CXX% %CXXFLAGS% %INCLUDES% /c %%f /Fo%OUTPUT_DIR%\!OBJ!
    if errorlevel 1 (
        echo Failed to compile %%f
        exit /b 1
    )
)

REM 链接可执行文件
echo Linking %EXECUTABLE%...
%CXX% %CXXFLAGS% %INCLUDES% /Fe%EXECUTABLE% %OUTPUT_DIR%\*.obj %LIBS%
if errorlevel 1 (
    echo Failed to link executable
    exit /b 1
)

echo Build completed successfully!
echo Executable: %EXECUTABLE%

REM 清理临时文件
del "%OUTPUT_DIR%\*.obj"

endlocal
