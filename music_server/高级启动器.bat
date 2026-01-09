@echo off
title Music Server Advanced Launcher
color 0A

:menu
cls
echo.
echo  ====================================
echo       Music Server Advanced Launcher
echo  ====================================
echo.
echo  1. Start Server (Normal)
echo  2. Start Server (Debug Mode)
echo  3. View Log Files
echo  4. Clear Log Files
echo  5. Exit
echo.
set /p choice=Please select an option (1-5): 

if "%choice%"=="1" goto start_normal
if "%choice%"=="2" goto start_debug
if "%choice%"=="3" goto view_logs
if "%choice%"=="4" goto clear_logs
if "%choice%"=="5" goto exit

:start_normal
cls
echo.
echo  Starting music server (Normal Mode)...
echo.
python server_fixed.py
goto menu

:start_debug
cls
echo.
echo  Starting music server (Debug Mode)...
echo.
python server_fixed.py --debug
goto menu

:view_logs
cls
echo.
echo  Opening log files...
echo.
cd /d D:\音乐服务器
if exist "music_server_debug.log" (
    notepad music_server_debug.log
) else (
    echo Log file not found!
    pause
)
goto menu

:clear_logs
cls
echo.
echo  Are you sure you want to clear log files? (Y/N)
set /p confirm=
if /i "%confirm%"=="Y" (
    cd /d D:\音乐服务器
    if exist "music_server_debug.log" (
        del music_server_debug.log
        echo Log file cleared!
    ) else (
        echo Log file not found!
    )
)
pause
goto menu

:exit
cls
echo.
echo  Thank you for using Music Server!
echo.
timeout /t 3 >nul
exit
