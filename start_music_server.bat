@echo off
chcp 65001 > nul
title Music Server
echo Starting music server...
echo.
C:\Users\Administrator\.platformio\python3\python.exe d:\xiaozhi\xiaozhi-yuanma\music_server.py
pause
