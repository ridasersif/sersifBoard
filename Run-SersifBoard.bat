@echo off
set "PATH=C:\msys64\ucrt64\bin;%PATH%"
if not exist "%~dp0build\install\bin\SersifBoard.exe.new" goto check_defaults
for /L %%i in (1,1,3) do (
    move /Y "%~dp0build\install\bin\SersifBoard.exe.new" "%~dp0build\install\bin\SersifBoard.exe" >nul 2>&1
    if not exist "%~dp0build\install\bin\SersifBoard.exe.new" (
        powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0Apply-SersifDefaults.ps1" >nul 2>&1
        goto check_defaults
    )
    timeout /t 1 /nobreak >nul
)
:check_defaults
if exist "%~dp0.sersif_apply_defaults" (
    powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0Apply-SersifDefaults.ps1" >nul 2>&1
    del /F /Q "%~dp0.sersif_apply_defaults" >nul 2>&1
)
start "" "%~dp0build\install\bin\SersifBoard.exe" %*
