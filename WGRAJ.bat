@echo off
rem Okno do wgrywania programow do ESP RSSI i ESP WiFi.
start "LabTimeOSD" /min powershell.exe -NoProfile -ExecutionPolicy Bypass -STA -File "%~dp0wgrywanie\wgraj.ps1"
