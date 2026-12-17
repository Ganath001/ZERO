@echo off
rem Image -> 3D via Hunyuan3D. Same arguments as gen3d.py.
"%~dp0.venv\Scripts\python.exe" "%~dp0gen3d.py" %*
