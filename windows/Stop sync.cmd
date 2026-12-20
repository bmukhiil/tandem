@echo off
set "TANDEM_FOLDER=%~dp0"
powershell.exe -NoProfile -Command "$target = Join-Path $env:TANDEM_FOLDER 'tandem.exe'; Get-Process -Name tandem -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq $target } | Stop-Process"
