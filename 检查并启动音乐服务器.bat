@echo off
chcp 65001 > nul
title Music Server Setup

echo ===================================
echo 音乐服务器启动器
echo ===================================
echo.

echo 检查Python安装...
python --version >nul 2>&1
if %errorlevel% neq 0 (
    echo [错误] 未检测到Python安装！
    echo.
    echo 请先安装Python：
    echo 1. 访问 https://www.python.org/downloads/
    echo 2. 下载并安装最新版Python
    echo 3. 安装时勾选"Add Python to PATH"选项
    echo.
    echo 安装完成后，请重新运行此脚本
    pause
    exit /b 1
)

echo [成功] Python已安装
python --version

echo.
echo 检查Flask安装...
python -c "import flask" >nul 2>&1
if %errorlevel% neq 0 (
    echo [信息] 正在安装Flask...
    python -m pip install flask
    if %errorlevel% neq 0 (
        echo [错误] Flask安装失败！
        echo 请尝试手动运行: python -m pip install flask
        pause
        exit /b 1
    )
    echo [成功] Flask安装完成
) else (
    echo [成功] Flask已安装
)

echo.
echo 启动音乐服务器...
python d:\xiaozhi\xiaozhi-yuanma\music_server.py

pause
