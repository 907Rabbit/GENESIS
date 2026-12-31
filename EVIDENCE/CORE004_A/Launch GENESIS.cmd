@echo off
setlocal
set "GAME=%~dp0Windows\GenesisBenchmark.exe"
if not exist "%GAME%" set "GAME=%~dp0WindowsNoEditor\GenesisBenchmark.exe"
if not exist "%GAME%" set "GAME=%~dp0GenesisBenchmark.exe"
if not exist "%GAME%" (
    echo The packaged GenesisBenchmark.exe was not found next to this launcher.
    exit /b 1
)
start "GENESIS" "%GAME%" -d3d12 -windowed -ResX=1280 -ResY=720 -ForceRes -GN001Graphite "-UserDir=%~dp0UserData" %*
