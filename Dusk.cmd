@echo off
setlocal EnableExtensions DisableDelayedExpansion
set "BIN=%~dp0Win64\FlowForgeLab\Binaries\Win64"
set "GAME=%BIN%\FlowForgeLab.exe"
if not exist "%GAME%" (
    echo Please keep Win64 next to this launcher.
    pause
    exit /b 2
)
set "API=-d3d11"
if /i "%~1"=="12" set "API=-d3d12 -sm5"
start "FlowForge | Mist Run" /D "%BIN%" "%GAME%" -windowed -ResX=1280 -ResY=720 %API% -NoSplash -NoLoadingScreen -NoStartupMovies -NoHMD -NoSound -NoScreenMessages -notraceserver -NoAnalytics -FlowClean -MistRun -FlowMode=7 -ForgePath=3 -ForgeTake=28 -DuetStart=-1.36 -Sunset -ForgeQuality=1 -ForgeAA=1 -LampFog=3 -LampList=4 -ShadowPolicy=0
exit /b %ERRORLEVEL%
