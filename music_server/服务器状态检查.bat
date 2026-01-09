@echo off
title Music Server Status Checker
color 0A

:menu
cls
echo.
echo  ====================================
echo       Music Server Status Checker
echo  ====================================
echo.
echo  1. Check Server Process
echo  2. Check Port Usage
echo  3. Test Server Connection
echo  4. Restart Server
echo  5. Exit
echo.
set /p choice=Please select an option (1-5): 

if "%choice%"=="1" goto check_process
if "%choice%"=="2" goto check_port
if "%choice%"=="3" goto test_connection
if "%choice%"=="4" goto restart_server
if "%choice%"=="5" goto exit

:check_process
cls
echo.
echo  Checking for music server process...
echo.
tasklist | findstr python.exe > nul
if %errorlevel%==0 (
    echo Python process found, server may be running
) else (
    echo Python process not found, server may not be running
)
echo.
echo Press any key to return to menu...
pause > nul
goto menu

:check_port
cls
echo.
echo  Checking port 5000 usage...
echo.
netstat -an | findstr :5000 > nul
if %errorlevel%==0 (
    echo Port 5000 is in use, server may be running
) else (
    echo Port 5000 is not in use, server may not be running
)
echo.
echo Press any key to return to menu...
pause > nul
goto menu

:test_connection
cls
echo.
echo  Testing server connection...
echo.
curl -s http://localhost:5000/api/hardware/status > nul
if %errorlevel%==0 (
    echo Server connection successful!
) else (
    echo Cannot connect to server, please check server status
)
echo.
echo Press any key to return to menu...
pause > nul
goto menu

:restart_server
cls
echo.
echo  Stopping music server process...
echo.
taskkill /f /im python.exe > nul 2>&1
echo.
echo  Waiting 3 seconds before restart...
timeout /t 3 > nul
echo.
echo  Starting music server...
start python server_fixed.py
echo.
echo Server has been restarted!
echo.
echo Press any key to return to menu...
pause > nul
goto menu

:exit
cls
echo.
echo  Thank you for using Music Server Status Checker!
echo.
timeout /t 2 >nul
exit
