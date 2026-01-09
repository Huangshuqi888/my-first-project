@echo off
title Music Server Launcher
color 0A

echo.
echo  ====================================
echo       Music Server Launcher
echo  ====================================
echo.

echo Starting music server...
echo.

python server_fixed.py

echo.
echo Server stopped. Press any key to exit...
pause > nul
