@echo off
set "TANDEM_FOLDER=%~dp0"
powershell.exe -NoProfile -Command "$target = Join-Path $env:TANDEM_FOLDER 'tandem.exe'; if (Get-Process -Name tandem -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq $target }) {exit 2} else {exit 0}"
if errorlevel 2 (
 echo Tandem is already open. Use Stop sync before starting again.
 pause
 exit /b
)
"%~dp0tandem.exe" sync
if errorlevel 1 pause
