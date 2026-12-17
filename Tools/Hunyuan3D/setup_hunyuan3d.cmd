@echo off
rem One-time setup for Tools\Hunyuan3D. Light: only installs gradio_client in a local venv.
rem   setup_hunyuan3d.cmd          hosted route (no GPU needed)
rem   setup_hunyuan3d.cmd local    also prints the local-GPU install steps after a VRAM check
setlocal
set HERE=%~dp0
where nvidia-smi >nul 2>nul && nvidia-smi --query-gpu=name,memory.total --format=csv,noheader
if not exist "%HERE%.venv\Scripts\python.exe" (
  py -3 -m venv "%HERE%.venv" || python -m venv "%HERE%.venv" || (echo Python 3 not found & exit /b 1)
)
"%HERE%.venv\Scripts\python.exe" -m pip install -q --upgrade pip gradio_client pillow || exit /b 1
echo Hosted route ready: Tools\Hunyuan3D\gen3d.cmd ^<image^> --name X --out Tools\X\Generated
if /i "%1"=="local" (
  echo Local route ^(10 GB VRAM shape, 21 GB texture^), run by hand:
  echo   git clone https://github.com/Tencent-Hunyuan/Hunyuan3D-2.1 D:\Hunyuan3D-2.1
  echo   then follow its README with Python 3.10 + torch 2.5.1 cu124, and set HY3D_REPO=D:\Hunyuan3D-2.1
)
