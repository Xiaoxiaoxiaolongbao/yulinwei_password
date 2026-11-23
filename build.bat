@echo off
setlocal
cd /d "%~dp0"

where g++ >nul 2>nul
if errorlevel 1 (
    echo [!] 未找到 g++，请先安装 MinGW-w64 并把它加入 PATH
    exit /b 1
)

echo 正在编译 yulinwei_password.exe ...
g++ -std=c++17 -O2 -static -s -o yulinwei_password.exe main.cpp
if errorlevel 1 (
    echo [!] 编译失败
    exit /b 1
)

echo.
echo 编译完成：%~dp0yulinwei_password.exe
echo 直接运行 yulinwei_password.exe 即可（会自动定位育林卫安装目录）
endlocal
