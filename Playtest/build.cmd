@echo off
if /I not "%~1"=="ZeroSolo" if /I not "%~1"=="RulesTest" exit /b 2
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /EHsc /O2 /MT %1.cpp user32.lib gdi32.lib opengl32.lib /Fe:%1.exe
if errorlevel 1 exit /b 1
start "" /wait "%~1.exe" --test
exit /b %errorlevel%
