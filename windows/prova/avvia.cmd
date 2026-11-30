@echo off
rem prove del programma per windows in qemu (build/prova-windows.sh): windows lo lancia a ogni accesso dal disco
rem fat delle prove, %1 e' la sua lettera. il programma sta in %1\resurgo. tre giri, segnati da file sul disco:
rem   1 installa (6 GB) e riavvia: al menu si sceglie resurgo dal monitor di qemu
rem   2 rapporto, "Togli Resurgo", rapporto; poi installa di nuovo, cancella C:\Resurgo\sistema.img (come fa
rem     l'installatore di resurgo alla fine) e riavvia
rem   3 rapporto: la pulizia all'avvio deve aver tolto la voce di avvio; poi spegne
set D=%1
mode COM1: BAUD=115200 PARITY=N DATA=8 STOP=1 >nul
echo MISURA windows accesso %DATE% %TIME% > COM1
if exist %D%\giro3.txt goto fine
if exist %D%\giro2.txt goto giro3
if exist %D%\giro1.txt goto giro2

echo si > %D%\giro1.txt
set RESURGO_PROVA=installa:6:riavvia
call "%D%\resurgo\Installa Resurgo.cmd"
copy /y %TEMP%\resurgo-installa.txt %D%\registro.txt >nul
echo MISURA windows il programma non ha riavviato > COM1
goto :eof

:giro2
echo si > %D%\giro2.txt
echo MISURA scatta windows-di-nuovo > COM1
call :rapporto dopo-installa
set RESURGO_PROVA=togli
call "%D%\resurgo\Installa Resurgo.cmd"
call :rapporto dopo-togli
set RESURGO_PROVA=installa:6
call "%D%\resurgo\Installa Resurgo.cmd"
call :rapporto reinstallato
del /f C:\Resurgo\sistema.img
shutdown /r /t 5
goto :eof

:giro3
echo si > %D%\giro3.txt
call :rapporto dopo-pulizia
:fine
echo MISURA fine > COM1
shutdown /s /t 5
goto :eof

:rapporto
set R=%D%\rapporto-%1.txt
echo == %1 > %R%
bcdedit /enum >> %R% 2>&1
echo == C:\Resurgo >> %R%
dir /a C:\Resurgo >> %R% 2>&1
type C:\Resurgo\scelte.json >> %R% 2>&1
echo == ProgramData >> %R%
dir /a C:\ProgramData\Resurgo >> %R% 2>&1
schtasks /query /tn Resurgo >> %R% 2>&1
echo list volume > %TEMP%\dp.txt
diskpart /s %TEMP%\dp.txt >> %R% 2>&1
copy /y %TEMP%\resurgo-installa.txt %D%\registro.txt >nul
set N=0
for /f %%n in ('bcdedit /enum ^| find /c "Resurgo"') do set N=%%n
echo MISURA windows rapporto %1: voci resurgo nel menu %N% > COM1
if exist C:\Resurgo\sistema.img (echo MISURA windows rapporto %1: C:\Resurgo c'e' > COM1) else (echo MISURA windows rapporto %1: C:\Resurgo non c'e' > COM1)
goto :eof
