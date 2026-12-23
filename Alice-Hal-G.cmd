@echo off
setlocal
cd /d "%~dp0"
set "PS3_VERBOSE=0"
set "PS3_EXTRA_PLAYERS=%CD%\analysis\alice_hal_g\players"
if not defined PS3_MOD_NAGA set "PS3_MOD_NAGA=1"
if not defined PS3_MOD_NAGA_DIR set "PS3_MOD_NAGA_DIR=%CD%\mods\white-naga"
python tools\build_extra_players.py
if errorlevel 1 (
    echo No se pudo preparar Alice y Hal-G. Comprueba el dump PAL BLES00758.
    pause
    exit /b 1
)
if /i "%~1"=="--check" exit /b 0
call BakuganBrawlers.cmd
exit /b %ERRORLEVEL%
