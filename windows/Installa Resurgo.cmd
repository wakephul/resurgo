@echo off
rem avvia il programma per installare resurgo accanto a windows, con i permessi di amministratore
rem (fltmc riesce solo da amministratore; "elevato" evita di chiedere all'infinito se qualcosa va storto)
fltmc >nul 2>&1
if not errorlevel 1 goto amministratore
if "%~1"=="elevato" goto amministratore
echo Windows chiede il permesso di amministratore: rispondi Si.
powershell -NoProfile -Command "Start-Process -FilePath '%~f0' -ArgumentList elevato -Verb RunAs"
exit /b
:amministratore
echo Si apre la finestra di Resurgo. Non chiudere questa finestra.
powershell -NoProfile -STA -ExecutionPolicy Bypass -File "%~dp0installa.ps1"
if errorlevel 1 pause
