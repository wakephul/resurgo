#!/bin/sh
# un windows vero in qemu per provare il programma per windows (windows/). gira dentro alpine:3.24:
#   docker run -d --name resurgo-win --device /dev/kvm -v "$PWD":/resurgo -v CARTELLA:/vm \
#     alpine:3.24 /resurgo/build/prova-windows.sh installa|avvia
# CARTELLA contiene windows.qcow2 (il disco, 40 GB), win.iso per installa, prove.img (disco fat delle prove,
# lo prepara "disco": dentro va avvia.cmd, che windows lancia a ogni accesso).
# pc col bios e disco mbr, come i pc vecchi. FIRMWARE=uefi per l'avvio uefi.
# la seriale (COM1 in windows, ttyS0 in resurgo) finisce in /vm/seriale.log: come in prova-qemu.sh,
# "MISURA scatta nome" fa una foto /vm/windows-nome.png, "MISURA tasti ..." manda tasti, "MISURA fine" chiude.
# RTC=2025-06-01T10:00:00 fa partire l orologio da li' (la valutazione di windows scaduta lo spegne ogni ora).
# il monitor di qemu resta in /vm/monitor (docker exec resurgo-win monitor "sendkey ret")
set -eu
MODO=${1:?"installa, avvia o disco"}
V=/vm
apk add -q --no-cache qemu-system-x86_64 qemu-img socat imagemagick mtools dosfstools >/dev/null

if [ "$MODO" = disco ]; then
	# disco da 1 GB con una partizione fat e dentro la cartella /vm/prove (windows non legge un disco fisso
	# senza tabella delle partizioni). per rileggerlo: mcopy -i /vm/prove.img@@1M
	apk add -q --no-cache sfdisk >/dev/null
	rm -f $V/prove.img /tmp/fat.img
	mkfs.vfat -F 32 -n PROVE -C /tmp/fat.img 1047552 >/dev/null
	mcopy -s -i /tmp/fat.img $V/prove/* ::/
	truncate -s 1G $V/prove.img
	echo 'start=1MiB, type=c' | sfdisk -q $V/prove.img
	dd if=/tmp/fat.img of=$V/prove.img bs=1M seek=1 conv=notrunc status=none
	exit 0
fi

[ -f $V/windows.qcow2 ] || qemu-img create -q -f qcow2 $V/windows.qcow2 40G
DISCHI="-device ahci,id=ahci -drive file=$V/windows.qcow2,if=none,id=d0,discard=unmap,cache=unsafe -device ide-hd,drive=d0,bus=ahci.0,rotation_rate=1"
if [ "$MODO" = installa ]; then
	mkfs.vfat -C /tmp/floppy.img 1440 >/dev/null
	mcopy -i /tmp/floppy.img /resurgo/windows/prova/autounattend.xml ::/
	DISCHI="$DISCHI -drive file=${ISO:-$V/win.iso},media=cdrom,if=none,id=cd -device ide-cd,drive=cd,bus=ide.1 -fda /tmp/floppy.img -boot order=dc"
else
	[ -f $V/prove.img ] && DISCHI="$DISCHI -drive file=$V/prove.img,format=raw,if=none,id=d1 -device ide-hd,drive=d1,bus=ahci.1"
fi
FW=""
if [ "${FIRMWARE:-}" = uefi ]; then
	apk add -q --no-cache ovmf >/dev/null
	[ -f $V/variabili.fd ] || cp /usr/share/ovmf/bios.bin $V/variabili.fd 2>/dev/null || true
	FW="-bios /usr/share/ovmf/bios.bin"
fi
rm -f $V/monitor
: > $V/seriale.log
qemu-system-x86_64 -machine pc -accel kvm -cpu host -m ${RAM:-4096} -smp 4 $FW $DISCHI \
	-vga std -display none -nic none -rtc base=${RTC:-localtime} \
	-serial file:$V/seriale.log -monitor unix:$V/monitor,server,nowait &
PID=$!
mon() { echo "$1" | socat - UNIX-CONNECT:$V/monitor >/dev/null; }
foto() { mon "screendump /tmp/$1.ppm"; sleep 1; magick /tmp/$1.ppm "$V/windows-$1.png"; }
fatte=0; premuti=0; t=0
while kill -0 $PID 2>/dev/null; do
	sleep 1; t=$((t + 1))
	# una foto ogni 20 secondi, per vedere a che punto e'
	[ $((t % 20)) = 0 ] && { foto ultimo 2>/dev/null || true; }
	gruppi=$(grep -a "MISURA tasti " $V/seriale.log | sed 's/.*MISURA tasti //' | tr -dc 'a-z0-9 \n-')
	n=$(printf '%s\n' "$gruppi" | grep -c . || true)
	while [ "$premuti" -lt "$n" ]; do
		premuti=$((premuti + 1))
		for k in $(printf '%s\n' "$gruppi" | sed -n "${premuti}p"); do mon "sendkey $k"; sleep 0.3; done
	done
	richieste=$(grep -a "MISURA scatta " $V/seriale.log | sed 's/.*MISURA scatta //' | tr -dc 'a-z0-9-\n')
	n=$(printf '%s\n' "$richieste" | grep -c . || true)
	while [ "$fatte" -lt "$n" ]; do fatte=$((fatte + 1)); foto "$(printf '%s\n' "$richieste" | sed -n "${fatte}p")"; done
	# resurgo installato riavvia per far partire windows: frecce giu' finche' compare il menu di grub (le frecce
	# fermano l'attesa), la foto, poi invio sulla voce di windows
	if [ "$(grep -a -c "MISURA riavvio verso windows" $V/seriale.log)" -gt "${versowin:-0}" ]; then
		versowin=$((${versowin:-0} + 1))
		for i in $(seq 30); do mon "sendkey down"; sleep 1; done
		foto grub; mon "sendkey ret"
	fi
	if grep -a -q "MISURA fine" $V/seriale.log; then mon quit; fi
done
echo "qemu chiuso dopo $t secondi"
