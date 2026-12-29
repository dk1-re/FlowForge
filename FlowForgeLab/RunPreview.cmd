@echo off
setlocal EnableExtensions
set "UE=%~1"
if not defined UE set "UE=%UE56_ROOT%"
if not defined UE if exist "D:\UE5\UE_5.6\Engine\Binaries\Win64\UnrealEditor.exe" set "UE=D:\UE5\UE_5.6"
if not defined UE if exist "%ProgramFiles%\Epic Games\UE_5.6\Engine\Binaries\Win64\UnrealEditor.exe" set "UE=%ProgramFiles%\Epic Games\UE_5.6"
if not defined UE set /p "UE=Enter the UE_5.6 installation folder: "
set "UE=%UE:"=%"
if not exist "%UE%\Engine\Binaries\Win64\UnrealEditor.exe" goto :fail
if not exist "%~dp0Binaries\Win64\UnrealEditor-FlowForgeLab.dll" goto :fail
set "API=-d3d11"
if /i "%~2"=="12" set "API=-d3d12 -sm5"
start "" "%UE%\Engine\Binaries\Win64\UnrealEditor.exe" "%~dp0FlowForgeLab.uproject" -game %API% -windowed -ResX=1280 -ResY=720 -NoScreenMessages -FlowClean -MistRun -FlowMode=7 -ForgePath=3 -ForgeTake=28 -DuetStart=-1.36 -Night -ForgeQuality=1 -ForgeAA=1 -LampFog=3 -LampList=4 -ShadowPolicy=0
exit /b 0
:fail
echo Run PrepareUE56.cmd with your UE_5.6 folder first.
pause
exit /b 1
