@echo off
echo Both devices will leave Windows. Return manually with keyboard 2 and mouse 1.
choice /M "Switch both to MacBook"
if errorlevel 2 exit /b
"%~dp0tandem.exe" both
if errorlevel 1 pause
