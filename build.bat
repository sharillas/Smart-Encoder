@echo off
REM Build do Smart Encoder (assets + PyInstaller)
setlocal
cd /d "%~dp0"

echo === Smart Encoder :: build ===

REM Garante dependencias de build (silencioso se ja instaladas).
python -m pip install --upgrade pip >nul 2>&1
python -m pip install -r requirements.txt

REM Gera assets e compila.
python build.py

echo.
echo === Para criar o instalador: abre installer.iss no Inno Setup e compila ===
pause
endlocal
