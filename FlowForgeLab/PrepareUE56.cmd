@echo off
setlocal EnableExtensions
set "UE=%~1"
if not defined UE set "UE=%UE56_ROOT%"
if not defined UE if exist "D:\UE5\UE_5.6\Engine\Build\BatchFiles\Build.bat" set "UE=D:\UE5\UE_5.6"
if not defined UE if exist "%ProgramFiles%\Epic Games\UE_5.6\Engine\Build\BatchFiles\Build.bat" set "UE=%ProgramFiles%\Epic Games\UE_5.6"
if not defined UE set /p "UE=Enter the UE_5.6 installation folder: "
set "UE=%UE:"=%"
if not exist "%UE%\Engine\Build\BatchFiles\Build.bat" goto :missing
if not exist "%UE%\Engine\Binaries\ThirdParty\Python3\Win64\python.exe" goto :missing
"%UE%\Engine\Binaries\ThirdParty\Python3\Win64\python.exe" -B "%~dp0Tools\PrepareTemplate.py" "%UE%"
if errorlevel 1 goto :failed
if /i "%~2"=="content" exit /b 0
call "%UE%\Engine\Build\BatchFiles\Build.bat" FlowForgeLabEditor Win64 Development "-Project=%~dp0FlowForgeLab.uproject" -WaitMutex -NoHotReloadFromIDE -NoUBA -MaxParallelActions=1
if errorlevel 1 goto :failed
if not exist "%~dp0Content\Forge\FlowGallery.umap" goto :assets
if not exist "%~dp0Content\Forge\M_FlowStone.uasset" goto :assets
goto :done
:assets
"%UE%\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%~dp0FlowForgeLab.uproject" -run=FlowMaterials -unattended -NoSound -NullRHI -NoShaderCompile -DisablePython
if errorlevel 1 goto :failed
:done
if not exist "%~dp0Content\Duet\SK_Ellen.uasset" goto :cast
if not exist "%~dp0Content\Duet\SK_Astra.uasset" goto :cast
echo Ready. Open FlowForgeLab.uproject and press Play, or use RunPreview.cmd.
exit /b 0
:cast
echo Local characters are missing. See Motion.md for the local import command.
exit /b 4
:missing
echo A UE 5.6 install with Templates and Feature Packs, Python and C++ build tools is required.
:failed
echo Preparation stopped. See the error above.
pause
exit /b 1
