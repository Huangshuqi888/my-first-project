@echo off
chcp 65001 > nul
title Music Server
echo Starting music server...
echo.
cd /d "D:\MusicServer"
python server_fixed.py
pause
