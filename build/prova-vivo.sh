#!/bin/sh
# prove di resurgo che parte da un file e dalla rete, in qemu. gira in un container privilegiato (monta ntfs
# in loop, fa una rete privata con un bridge e due schede tap):
#   docker run --rm --privileged -v "$PWD":/resurgo -v "$PWD/out":/out alpine:3.24 /resurgo/build/prova-vivo.sh file|rete
# vuole l'immagine di prova e l'aggiornamento: costruisci.sh x86_64 con PROVA=vivo.
#   file: un disco "come windows", una partizione ntfs con Resurgo/sistema.img, kernel e initramfs, e grub
#         nell'mbr che parte con resurgo.vivo=file:<uuid>:/Resurgo/sistema.img
#   rete: un bridge con un router finto (dnsmasq che da' solo gli indirizzi), il server con resurgo dal suo disco
#         che accende resurgo-condividi, e un pc che parte dalla rete (FIRMWARE=uefi per l'uefi, ma
#         l'ovmf di alpine non parte dalla rete), installa
#         resurgo sul suo disco vuoto e poi riparte da li'
# lascia in /out: vivo-<modo>[-server].log (seriali), schermo-vivo-<modo>-*.png (foto chieste con "MISURA scatta")
set -eu

MODO=${1:?"file o rete"}
ARCH=x86_64
IMG=/out/resurgo-$ARCH-vivo.img
ATTESA=${ATTESA:-400}
apk add -q --no-cache qemu-system-x86_64 qemu-hw-display-virtio-vga imagemagick socat mtools ntfs-3g-progs \
	grub grub-bios zstd sfdisk dosfstools dnsmasq iproute2 ntfs-3g >/dev/null

# una macchina in qemu: nome, poi le opzioni in piu'. la seriale va in /out/vivo-NOME.log, il monitor in /tmp
macchina() {
	n=$1; shift
	qemu-system-x86_64 -accel kvm -m "${RAM:-1024}" -smp 2 -device virtio-vga -display none \
		-serial "file:/out/vivo-$n.log" -monitor "unix:/tmp/monitor-$n,server,nowait" "$@" &
	echo $! > "/tmp/pid-$n"
}
# aspetta "MISURA fine" sulla seriale della macchina, facendo le foto che chiede. dice dopo quanti secondi
segui() {
	n=$1; fatte=0; t=0
	while [ "$t" -lt "$ATTESA" ]; do
		sleep 1; t=$((t + 1))
		richieste=$(grep -a "MISURA scatta " "/out/vivo-$n.log" 2>/dev/null | sed 's/.*MISURA scatta //' | tr -dc 'a-z0-9-\n')
		k=$(printf '%s\n' "$richieste" | grep -c . || true)
		while [ "$fatte" -lt "$k" ]; do
			fatte=$((fatte + 1)); f=$(printf '%s\n' "$richieste" | sed -n "${fatte}p")
			echo "screendump /tmp/$f.ppm" | socat - "UNIX-CONNECT:/tmp/monitor-$n" >/dev/null; sleep 1
			magick "/tmp/$f.ppm" "/out/schermo-vivo-$n-$f.png"
		done
		if grep -a -q "MISURA fine" "/out/vivo-$n.log" 2>/dev/null; then break; fi
	done
	echo "screendump /tmp/ultima.ppm" | socat - "UNIX-CONNECT:/tmp/monitor-$n" >/dev/null; sleep 1
	magick /tmp/ultima.ppm "/out/schermo-vivo-$n.png"
	echo "$n: $t secondi"
}
spegni() { for p in /tmp/pid-*; do kill "$(cat "$p")" 2>/dev/null || true; done; }
trap spegni EXIT

V=/tmp/vivo
mkdir -p $V
mcopy -i "$IMG@@1M" ::/A/vmlinuz ::/A/initramfs $V/

if [ "$MODO" = file ]; then
	# la partizione di windows: ntfs con Resurgo/ dentro, come la lascia il programma per windows
	zstd -q -d "/out/aggiornamento-$ARCH-1/sistema.img.zst" -o $V/sistema.img
	truncate -s 1G $V/ntfs.img
	mkntfs -q -F -Q -s 512 -p 2048 -H 255 -S 63 -L Windows $V/ntfs.img
	UUID=$(blkid $V/ntfs.img | sed -n 's/.* UUID="\([^"]*\)".*/\1/p')
	mkdir -p /mnt/c
	# grub 2.14 non sa leggere un kernel da ntfs: le letture fino a 64 byte di un file non residente falliscono
	# ("run offset out of range", fs/ntfs.c read_data). kernel e initramfs stanno in un'immagine fat, avvio.img,
	# che grub apre con loopback: legge il file a settori interi
	K=$(( ($(du -k $V/vmlinuz $V/initramfs | awk '{s += $1} END {print s}') + 4096) ))
	mkfs.vfat -C -n RESURGO $V/avvio.img $K >/dev/null
	mcopy -i $V/avvio.img $V/vmlinuz $V/initramfs ::/
	# con ntfs-3g, come scriverebbe windows: le cartelle fatte da ntfs3 del kernel grub 2.14 non le legge
	ntfs-3g $V/ntfs.img /mnt/c
	mkdir /mnt/c/Resurgo
	cp $V/avvio.img $V/sistema.img /mnt/c/Resurgo/
	cat > /mnt/c/Resurgo/grub.cfg <<-EOF
	set timeout=0
	loopback avvio /Resurgo/avvio.img
	linux (avvio)/vmlinuz resurgo.vivo=file:$UUID:/Resurgo/sistema.img modules=erofs panic=10 console=ttyS0,115200 console=tty1 quiet psi=1
	initrd (avvio)/initramfs
	boot
	EOF
	umount /mnt/c
	rm -f $V/sistema.img $V/avvio.img
	# il disco: mbr con la partizione ntfs, grub nell'mbr che la cerca per uuid (come in costruisci.sh)
	truncate -s 1100M $V/disco.img
	printf 'label: dos\nstart=1MiB, size=1024MiB, type=7, bootable\n' | sfdisk -q $V/disco.img
	dd if=$V/ntfs.img of=$V/disco.img bs=1M seek=1 conv=notrunc status=none
	rm -f $V/ntfs.img
	# grub scrive anche sulla seriale: i suoi errori finiscono nel registro della prova
	printf 'serial --unit=0 --speed=115200\nterminal_output --append serial\nsearch --no-floppy --fs-uuid --set=root %s\necho "grub: disco $root"\nconfigfile ($root)/Resurgo/grub.cfg\n' "$UUID" > $V/primo.cfg
	grub-mkimage -O i386-pc -o $V/core.img -c $V/primo.cfg -p /Resurgo \
		biosdisk part_msdos ntfs fat loopback search search_fs_uuid configfile normal linux boot echo test serial terminal ls
	SETTORI=$(( ($(stat -c %s $V/core.img) + 511) / 512 ))
	dd if=$V/core.img of=$V/disco.img bs=512 seek=1 conv=notrunc status=none
	RESTO=$((SETTORI - 1))
	printf "$(printf '\\%03o\\%03o' $((RESTO % 256)) $((RESTO / 256)))" | dd of=$V/disco.img bs=1 seek=$((512 + 508)) conv=notrunc status=none
	dd if=/usr/lib/grub/i386-pc/boot.img of=$V/disco.img bs=440 count=1 conv=notrunc status=none
	echo "partizione ntfs $UUID"
	# senza rete; RETE=si gli da' internet (per la prova dei programmi in piu', PROVA=programmi)
	macchina file -drive file=$V/disco.img,format=raw,if=virtio $([ "${RETE:-}" = si ] && echo "-nic user,model=virtio-net-pci" || echo "-nic none")
	segui file
	exit 0
fi

# la rete: un bridge con il router finto, che da' gli indirizzi e basta (come quello di casa)
ip link add rete type bridge
ip addr add 10.77.0.1/24 dev rete
ip link set rete up
for t in tap0 tap1; do
	ip tuntap add $t mode tap
	ip link set $t master rete up
done
dnsmasq --port=0 --interface=rete --bind-interfaces --dhcp-range=10.77.0.50,10.77.0.99,12h \
	--log-dhcp --log-facility=/out/vivo-router.log --pid-file=/tmp/pid-router
cp "$IMG" $V/server.img
truncate -s 4G $V/server.img
macchina server -drive file=$V/server.img,format=raw,if=virtio \
	-netdev tap,id=n0,ifname=tap0,script=no,downscript=no -device virtio-net-pci,netdev=n0,mac=52:54:00:77:00:01
# il client parte quando il server condivide
t=0
until grep -a -q "MISURA condividi acceso" /out/vivo-server.log 2>/dev/null; do
	sleep 1; t=$((t + 1))
	[ "$t" -lt 300 ] || { echo "il server non condivide"; exit 1; }
done
echo "server pronto in $t secondi"
FW=""
if [ "${FIRMWARE:-}" = uefi ]; then
	cp /usr/share/qemu/edk2-i386-vars.fd /tmp/variabili.fd
	FW="-drive if=pflash,unit=0,format=raw,readonly=on,file=/usr/share/qemu/edk2-x86_64-code.fd -drive if=pflash,unit=1,format=raw,file=/tmp/variabili.fd"
fi
# il client ha un disco vuoto: dalla rete ci installa resurgo (misura-vivo), poi lo si riaccende senza rete
truncate -s 8G $V/client.img
macchina client $FW -boot n -drive file=$V/client.img,format=raw,if=virtio \
	-netdev tap,id=n1,ifname=tap1,script=no,downscript=no -device virtio-net-pci,netdev=n1,mac=52:54:00:77:00:02
segui client
kill "$(cat /tmp/pid-client)"; sleep 2
macchina installato $FW -drive file=$V/client.img,format=raw,if=virtio -nic none
segui installato
