@echo off
setlocal
set "PS=powershell.exe"
where pwsh.exe >nul 2>&1
if %ERRORLEVEL%==0 set "PS=pwsh.exe"
"%PS%" -NoProfile -ExecutionPolicy Bypass -File "%~dp0mcupack-setup.ps1" %*
exit /b %ERRORLEVEL%
