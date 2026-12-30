@echo off
title AeroCommand - Airport Flight Scheduling System
cd /d "%~dp0"
echo ==========================================================
echo   Starting AeroCommand (C++17 Backend + Web Frontend)
echo   URL: http://localhost:8080
echo ==========================================================
start "" "http://localhost:8080"
.\backend\airport_server.exe 8080
pause
