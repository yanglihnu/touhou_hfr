@echo off
setlocal EnableExtensions DisableDelayedExpansion
chcp 65001 >nul
set "PS_SCRIPT=%~dp0install_cn.ps1"
if not exist "%PS_SCRIPT%" (
    echo [ERROR] install_cn.ps1 not found next to setup_cn.bat.
    if not defined HFR_BATCH_NOPAUSE pause
    exit /b 1
)
set "PS_BIN=powershell.exe"
where pwsh.exe >nul 2>&1 && set "PS_BIN=pwsh.exe"
set "HFR_SETUP_TARGET=%~1"
"%PS_BIN%" -NoProfile -ExecutionPolicy Bypass -File "%PS_SCRIPT%" -Interactive
set "RC=%ERRORLEVEL%"
if not defined HFR_BATCH_NOPAUSE pause
exit /b %RC%
