@echo off
setlocal
chcp 65001 >nul 2>&1
set "PS=powershell.exe"
where pwsh.exe >nul 2>&1
if %ERRORLEVEL%==0 set "PS=pwsh.exe"
"%PS%" -NoProfile -ExecutionPolicy Bypass -File "%~dp0dist-install.ps1" %*
exit /b %ERRORLEVEL%
