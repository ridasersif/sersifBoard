@echo off
set "PATH=C:\msys64\ucrt64\bin;%PATH%"
if exist "%~dp0build\install\bin\xournalpp.exe.new" (
    move /Y "%~dp0build\install\bin\xournalpp.exe.new" "%~dp0build\install\bin\xournalpp.exe" >nul 2>&1
)
start "" "%~dp0build\install\bin\xournalpp.exe" %*
