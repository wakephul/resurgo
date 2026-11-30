@echo off
rem prove del programma per windows in qemu (build/prova-windows.sh): windows lo lancia a ogni accesso dal disco
rem fat delle prove, %1 e' la sua lettera. il programma sta in %1\resurgo. due giri, segnati da file sul disco:
rem   1 installa con un guasto voluto (deve tornare tutto com'era), installa, "Togli Resurgo", rida' lo spazio a C:,
rem     poi installa e riavvia. al menu di windows si sceglie resurgo dal monitor di qemu; resurgo parte dai file,
rem     si installa nello spazio liberato (build/prova/misura-windows) e riparte da grub, che poi avvia windows
rem   2 rapporto: la pulizia all'avvio deve aver tolto C:\Resurgo e la voce di avvio; poi spegne
set D=%1
mode COM1: BAUD=115200 PARITY=N DATA=8 STOP=1 >nul
echo MISURA windows accesso %DATE% %TIME% > COM1
if exist %D%\giro2.txt goto fine
if exist %D%\giro1.txt goto giro2

echo si > %D%\giro1.txt
rem resti di una prova precedente: via, e C: di nuovo intera
if exist C:\Resurgo (set RESURGO_PROVA=togli& call "%D%\resurgo\Installa Resurgo.cmd"& call :allarga)
call :rapporto prima
set RESURGO_GUASTO=voce
set RESURGO_PROVA=installa:8
call "%D%\resurgo\Installa Resurgo.cmd"
set RESURGO_GUASTO=
call :rapporto dopo-guasto
call "%D%\resurgo\Installa Resurgo.cmd"
call :rapporto installato
set RESURGO_PROVA=togli
call "%D%\resurgo\Installa Resurgo.cmd"
call :rapporto tolto
rem lo spazio lasciato libero da "Togli Resurgo" torna a C:, come dice la finestra (Estendi volume)
call :allarga
call :rapporto riallargato
set RESURGO_PROVA=installa:8:riavvia
call "%D%\resurgo\Installa Resurgo.cmd"
echo MISURA windows il programma non ha riavviato > COM1
goto :eof

:giro2
echo si > %D%\giro2.txt
call :rapporto dopo-resurgo
echo MISURA scatta desktop-dopo > COM1
:fine
echo MISURA fine > COM1
shutdown /s /t 10
goto :eof

:allarga
(echo select volume C& echo extend) > %TEMP%\dp.txt
diskpart /s %TEMP%\dp.txt >nul 2>&1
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
(echo select disk 0& echo list partition) > %TEMP%\dp.txt
diskpart /s %TEMP%\dp.txt >> %R% 2>&1
copy /y %TEMP%\resurgo-installa.txt %D%\registro.txt >nul 2>&1
set N=0
for /f %%n in ('bcdedit /enum ^| find /c "Resurgo"') do set N=%%n
set C=?
for /f %%s in ('powershell -NoProfile -Command "(Get-Volume C).Size"') do set C=%%s
echo MISURA windows rapporto %1: voci resurgo %N%, C: %C% byte > COM1
if exist C:\Resurgo (echo MISURA windows rapporto %1: C:\Resurgo c'e' > COM1) else (echo MISURA windows rapporto %1: C:\Resurgo non c'e' > COM1)
goto :eof
