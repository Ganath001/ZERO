@echo off
setlocal
set "UE=D:\UR\UE_5.9\Engine\Binaries\Win64\UnrealEditor.exe"
if not exist "%UE%" set "UE=%ProgramFiles%\Epic Games\UE_5.9\Engine\Binaries\Win64\UnrealEditor.exe"
if not exist "%UE%" (
 echo Unreal Engine 5.9 was not found. Open ZeroStrike.uproject in your engine installation.
 pause
 exit /b 1
)
if not exist "%~dp0Binaries\Win64\UnrealEditor-ZeroStrike.dll" (
 echo Build ZeroStrikeEditor for Win64 Development and open the project in the full editor once first.
 pause
 exit /b 1
)
start "Zero Strike" "%UE%" "%~dp0ZeroStrike.uproject" -game -NoShaderWorker -NoSplash -NoZenAutoLaunch -DDC-ForceMemoryCache
