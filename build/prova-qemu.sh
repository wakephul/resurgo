#!/bin/sh
# avvia un'immagine in qemu senza schermo, aspetta e salva una foto dello schermo.
# gira dentro un container alpine:3.24 (con --device /dev/kvm se c'e'):
#   docker run --rm --device /dev/kvm -v "$PWD/out":/out alpine:3.24 /resurgo/build/prova-qemu.sh x86_64
# lascia in /out: avvio-<arch>.log (console seriale) e schermo-<arch>.png
# per le prove dell'installatore:
#   AVVIA=/out/file.img          avvia quel disco (senza copiarlo) invece dell'immagine costruita
#   DISCHI_IN_PIU="/out/a.img:24 /out/b.img"   dischi in piu', creati vuoti coi GB dati se non ci sono;
#                                 ognuno ha come numero di serie il nome del file senza .img
#   SCATTI="4:menu"              foto a tempo (secondi dall'accensione), per esempio del menu di grub
#   VARIABILI=/out/variabili.fd  variabili uefi che restano da una prova all'altra (le voci di efibootmgr)
#   RAM=1024 NUCLEI=2 DISCO_GB=4  memoria in MB, processori e grandezza del disco (non lo rimpicciolisce)
#   MODELLO_CPU=Nehalem           sui pc, il processore di qemu (senza: qemu64, che e' x86-64-v1)
#   CHIAVETTA=1                   una chiavetta usb finta (fat, etichetta CHIAVETTA) che la macchina attacca e stacca
#                                 scrivendo "MISURA chiavetta attacca" o "MISURA chiavetta stacca" sulla seriale
#   TELEFONO=1                    un telefono finto usato da modem (usb-net di qemu, rndis e cdc, con la rete user):
#                                 "MISURA telefono attacca" o "MISURA telefono stacca" sulla seriale
# sempre: "MISURA cavo stacca" o "MISURA cavo attacca" sulla seriale stacca o riattacca il cavo di eth0 (set_link)
set -eu

ARCH=${1:?"architettura"}
ATTESA=${ATTESA:-60}
IMG=/out/resurgo-$ARCH${PROVA:+-$PROVA}${NOME:+-$NOME}.img
# sigla dei file di uscita: piu' prove della stessa architettura possono girare insieme
SIGLA=${NOME:+-$NOME}${RAM:+-$RAM}${NUCLEI:+-$NUCLEI}${GIRO:+-$GIRO}
case $ARCH in
	x86) QEMU=qemu-system-i386; PKG=qemu-system-i386 ;;
	x86_64) QEMU=qemu-system-x86_64; PKG=qemu-system-x86_64 ;;
	aarch64) QEMU=qemu-system-aarch64; PKG=qemu-system-aarch64 ;;
	armv7) QEMU=qemu-system-arm; PKG=qemu-system-arm ;;
	riscv64) QEMU=qemu-system-riscv64; PKG=qemu-system-riscv64 ;;
	*) echo "architettura non ancora supportata: $ARCH" >&2; exit 1 ;;
esac
apk add -q --no-cache $PKG qemu-hw-display-virtio-vga qemu-hw-display-virtio-gpu qemu-hw-display-virtio-gpu-pci imagemagick socat mtools >/dev/null

ACC="-accel tcg"
[ -c /dev/kvm ] && ACC="-accel kvm"
USB="-device qemu-xhci -device usb-kbd"
case $ARCH in
	aarch64)
		CPU=max; [ -c /dev/kvm ] && CPU=host
		MACCHINA="-M virt -cpu $CPU -bios /usr/share/qemu/edk2-aarch64-code.fd $USB"; VIDEO=virtio-gpu-pci ;;
	armv7)
		MACCHINA="-M virt,highmem=off -cpu cortex-a15 -bios /usr/share/qemu/edk2-arm-code.fd $USB"; VIDEO=virtio-gpu-pci ;;
	riscv64)
		if [ "${FIRMWARE:-uboot}" = edk2 ]; then
			# opensbi (predefinito) passa a edk2 nella flash, edk2 avvia grub; edk2 vuole anche la flash
			# delle variabili, scrivibile. si ferma a BdsDxe prima di grub, per questo di solito si usa u-boot
			cp /usr/share/qemu/edk2-riscv-vars.fd /tmp/variabili.fd
			MACCHINA="-M virt -drive if=pflash,unit=0,format=raw,readonly=on,file=/usr/share/qemu/edk2-riscv-code.fd -drive if=pflash,unit=1,format=raw,file=/tmp/variabili.fd $USB"
		else
			# opensbi (predefinito) passa a u-boot in modo s, u-boot trova EFI/BOOT/BOOTRISCV64.EFI e avvia grub.
			# u-boot per qemu riscv64 c'e' solo nel pacchetto riscv64 di alpine: si scarica quello, con le sue chiavi
			apk fetch -q --arch riscv64 --keys-dir /usr/share/apk/keys/riscv64 -o /tmp u-boot-qemu
			tar xzf /tmp/u-boot-qemu-*.apk -C /tmp usr/share/u-boot/qemu-riscv64_smode/u-boot.bin 2>/dev/null
			MACCHINA="-M virt -kernel /tmp/usr/share/u-boot/qemu-riscv64_smode/u-boot.bin -device virtio-rng-pci $USB"
		fi
		VIDEO=virtio-gpu-pci ;;
	*)
		# FIRMWARE=uefi prova l'avvio uefi dei pc (edk2 di qemu), senza quello il bios
		MACCHINA=${MODELLO_CPU:+-cpu $MODELLO_CPU}
		if [ "${FIRMWARE:-}" = uefi ]; then
			# edk2 va passato come flash (con -bios qemu non lo carica), con la flash delle variabili scrivibile
			E=x86_64; [ "$ARCH" = x86 ] && E=i386
			V=${VARIABILI:-/tmp/variabili.fd}
			[ -f "$V" ] && [ -n "${VARIABILI:-}" ] || cp /usr/share/qemu/edk2-i386-vars.fd "$V"
			MACCHINA="$MACCHINA -drive if=pflash,unit=0,format=raw,readonly=on,file=/usr/share/qemu/edk2-$E-code.fd -drive if=pflash,unit=1,format=raw,file=$V"
		fi
		VIDEO=virtio-vga ;;
esac
# RISOLUZIONE=1024x600 per provare gli schermi dei netbook
if [ -n "${RISOLUZIONE:-}" ]; then VIDEO="$VIDEO,xres=${RISOLUZIONE%x*},yres=${RISOLUZIONE#*x}"; fi
if [ -n "${AVVIA:-}" ]; then
	PRIMO=$AVVIA
else
	PRIMO=/tmp/disco.img
	cp "$IMG" $PRIMO
	# un disco da 4 GB, come la chiavetta piu' piccola: al primo avvio resurgo allarga i dati fino alla fine
	G=${DISCO_GB:-4}
	[ "$(stat -c %s $PRIMO)" -lt $((G * 1073741824)) ] && truncate -s "${G}G" $PRIMO
fi
# DISCO=usb: il disco attaccato come chiavetta usb (per provare le cose che si vedono solo dal vivo)
DISCO_QEMU="-drive file=$PRIMO,format=raw,if=none,id=primo,discard=unmap -device virtio-blk-pci,drive=primo,bootindex=0"
if [ "${DISCO:-}" = usb ]; then
	case $ARCH in x86|x86_64) DISCO_QEMU="-device qemu-xhci" ;; *) DISCO_QEMU="" ;; esac
	DISCO_QEMU="$DISCO_QEMU -drive file=$PRIMO,format=raw,if=none,id=chiavetta -device usb-storage,drive=chiavetta,bootindex=0"
fi
ALTRI=""; k=1
if [ -n "${CHIAVETTA:-}${TELEFONO:-}" ]; then
	[ -z "${CHIAVETTA:-}" ] || { truncate -s 64M /tmp/chiavetta.img && mformat -i /tmp/chiavetta.img -v CHIAVETTA ::; }
	case $ARCH in x86|x86_64) ALTRI="-device qemu-xhci" ;; esac
fi
for d in ${DISCHI_IN_PIU:-}; do
	f=${d%%:*}
	[ -f "$f" ] || truncate -s "${d#*:}G" "$f"
	s=$(basename "$f" .img | cut -c1-20)
	ALTRI="$ALTRI -drive file=$f,format=raw,if=none,id=altro$k -device virtio-blk-pci,drive=altro$k,serial=$s"
	k=$((k + 1))
done
$QEMU $ACC $MACCHINA -m ${RAM:-1024} -smp ${NUCLEI:-2} \
	$DISCO_QEMU $ALTRI \
	-device $VIDEO -display none \
	-netdev user,id=rete -device virtio-net-pci,netdev=rete,id=cavo \
	-serial file:/out/avvio-$ARCH$SIGLA.log \
	-monitor unix:/tmp/monitor,server,nowait &
PID=$!
# foto a richiesta: ogni riga "MISURA scatta NOME" sulla seriale fa una foto schermo-ARCH-NOME.png
foto() { echo "screendump /tmp/$1.ppm" | socat - UNIX-CONNECT:/tmp/monitor >/dev/null; sleep 1; magick /tmp/$1.ppm "/out/schermo-$ARCH$SIGLA-$1.png"; }
# tasti a richiesta: "MISURA tasti a b ret" sulla seriale li manda alla tastiera, uno alla volta (nomi di sendkey)
tasti() { for k in $1; do echo "sendkey $k" | socat - UNIX-CONNECT:/tmp/monitor >/dev/null; sleep 0.3; done; }
chiavetta() {
	case $1 in
		"chiavetta attacca") printf 'drive_add 0 if=none,id=chiavetta,format=raw,file=/tmp/chiavetta.img\ndevice_add usb-storage,drive=chiavetta,id=chiavetta\n' ;;
		"chiavetta stacca") echo "device_del chiavetta" ;;
		"telefono attacca") printf 'netdev_add user,id=telefono,net=10.0.9.0/24\ndevice_add usb-net,netdev=telefono,id=telefono\n' ;;
		"telefono stacca") printf 'device_del telefono\nnetdev_del telefono\n' ;;
		"cavo stacca") echo "set_link cavo off" ;;
		"cavo attacca") echo "set_link cavo on" ;;
	esac | socat - UNIX-CONNECT:/tmp/monitor >/dev/null
}
fatte=0; premuti=0; chiavi=0; t=0
while [ "$t" -lt "$ATTESA" ]; do
	sleep 1; t=$((t + 1))
	for s in ${SCATTI:-}; do [ "${s%%:*}" = "$t" ] && foto "${s#*:}"; done
	gruppi=$(grep -a "MISURA tasti " /out/avvio-$ARCH$SIGLA.log 2>/dev/null | sed 's/.*MISURA tasti //' | tr -dc 'a-z0-9_ \n-')
	n=$(printf '%s\n' "$gruppi" | grep -c . || true)
	while [ "$premuti" -lt "$n" ]; do premuti=$((premuti + 1)); tasti "$(printf '%s\n' "$gruppi" | sed -n "${premuti}p")"; done
	richieste=$(grep -a "MISURA scatta " /out/avvio-$ARCH$SIGLA.log 2>/dev/null | sed 's/.*MISURA scatta //' | tr -dc 'a-z0-9-\n')
	n=$(printf '%s\n' "$richieste" | grep -c . || true)
	while [ "$fatte" -lt "$n" ]; do fatte=$((fatte + 1)); foto "$(printf '%s\n' "$richieste" | sed -n "${fatte}p")"; done
	azioni=$(grep -a -E "MISURA (chiavetta|telefono|cavo) " /out/avvio-$ARCH$SIGLA.log 2>/dev/null | sed 's/.*MISURA //' | tr -dc 'a-z \n')
	n=$(printf '%s\n' "$azioni" | grep -c . || true)
	while [ "$chiavi" -lt "$n" ]; do chiavi=$((chiavi + 1)); chiavetta "$(printf '%s\n' "$azioni" | sed -n "${chiavi}p")"; done
	# la prova ha finito prima del tempo
	if grep -a -q -E "MISURA ([0-9]+ s: )?fine" /out/avvio-$ARCH$SIGLA.log 2>/dev/null; then break; fi
done
echo "screendump /tmp/schermo.ppm" | socat - UNIX-CONNECT:/tmp/monitor >/dev/null
sleep 2
magick /tmp/schermo.ppm /out/schermo-$ARCH$SIGLA.png
kill $PID; wait $PID 2>/dev/null || true
# i rapporti sull'hardware che resurgo ha scritto nella partizione AVVIO (la prima, a 1 MiB)
rm -rf "/out/rapporti-$ARCH$SIGLA"
[ -n "${AVVIA:-}" ] || mcopy -s -n -i /tmp/disco.img@@1M ::/rapporti "/out/rapporti-$ARCH$SIGLA" 2>/dev/null || true
echo "fatto: /out/schermo-$ARCH$SIGLA.png"
