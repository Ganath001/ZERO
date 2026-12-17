@echo off
rem Runs a Blender build script headless (no window), from the repo root.
rem   Tools\Blender\run_blender.cmd Tools\Guns\build_guns.py sidewinder render
rem Set BLENDER_EXE to override the search.
setlocal enabledelayedexpansion
if "%~1"=="" (echo Usage: %~nx0 script.py [args...] & exit /b 1)
if not defined BLENDER_EXE (
  for /d %%D in ("%ProgramFiles%\Blender Foundation\Blender*") do (
    if exist "%%D\blender.exe" set "BLENDER_EXE=%%D\blender.exe"
  )
)
if not defined BLENDER_EXE (
  for /f "delims=" %%P in ('where blender 2^>nul') do if not defined BLENDER_EXE set "BLENDER_EXE=%%P"
)
if not defined BLENDER_EXE (echo Blender not found. Install it or set BLENDER_EXE. & exit /b 1)
set "SCRIPT=%~1"
shift
set "ARGS="
:loop
if "%~1"=="" goto run
set "ARGS=!ARGS! %1"
shift
goto loop
:run
echo Using "%BLENDER_EXE%"
"%BLENDER_EXE%" -b --factory-startup --python "%SCRIPT%" --%ARGS%
