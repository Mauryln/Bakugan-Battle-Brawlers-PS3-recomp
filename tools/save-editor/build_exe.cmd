@echo off
setlocal
cd /d "%~dp0"
set "PY=py -3"
where py >nul 2>nul || set "PY=python"
%PY% -m pip install --disable-pip-version-check --upgrade pyinstaller
if errorlevel 1 exit /b 1
%PY% -m PyInstaller --noconfirm --clean --onefile --windowed --name BakuganSaveEditor bakugan_save_editor.py
if errorlevel 1 exit /b 1
echo.
echo Listo: %~dp0dist\BakuganSaveEditor.exe
