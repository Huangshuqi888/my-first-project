@echo off
chcp 65001 > nul
title Music Server
echo Starting music server...
echo.
echo Installing Flask...
python -m pip install flask
echo.
echo Running music server...
python d:\xiaozhi\xiaozhi-yuanma\music_server.py
pause
