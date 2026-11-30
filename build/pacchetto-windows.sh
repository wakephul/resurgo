#!/bin/sh
# prepara il programma per windows a partire da un disco costruito da costruisci.sh:
#   docker run --rm -v "$PWD":/resurgo -v "$PWD/out":/out alpine:3.24 /resurgo/build/pacchetto-windows.sh x86_64
# (x86 in un container i386/alpine:3.24, come costruisci.sh)
# esce con /out/windows-<arch>/: il programma (windows/) e, nella stessa cartella, i file di resurgo:
#   sistema.img   la partizione sistemaA del disco (erofs)
#   avvio.img     fat con vmlinuz e initramfs da AVVIO/A (grub 2.14 non legge un kernel da ntfs, vedi
#                 prova-vivo.sh), e per il bios grub.cfg e i moduli di grub
#   resurgo.ldr   grub per il bios: lnxboot.img + un core.img piccolo, lo carica il menu di windows (bootsector)
#   grubx64.efi   grub per uefi (grubia32.efi per x86)
#   grub.cfg      la configurazione: la legge grub da C:\Resurgo
#   versione.txt  architettura e versione
set -eu
ARCH=${1:?"architettura: x86 o x86_64"}
QUI=$(cd "$(dirname "$0")" && pwd)
OUT=${OUT:-/out}
IMG=${IMG:-$OUT/resurgo-$ARCH.img}
D=$OUT/windows-$ARCH
L=/tmp/pacchetto-windows
case $ARCH in
	x86_64) EFI=x86_64-efi; FILE_EFI=grubx64.efi ;;
	x86) EFI=i386-efi; FILE_EFI=grubia32.efi ;;
	*) echo "il programma per windows c'e' solo per x86 e x86_64" >&2; exit 1 ;;
esac
apk add -q --no-cache grub grub-bios grub-efi mtools dosfstools >/dev/null
rm -rf "$D" "$L" && mkdir -p "$D" "$L"

# la tabella del disco: inizio e lunghezza (in settori) della seconda partizione, sistemaA
set -- $(od -An -tu4 -j$((446 + 16 + 8)) -N8 "$IMG")
INIZIO=$1; SETTORI=$2
# dentro la partizione solo quanto occupa erofs: blocchi (superblocco + 36) per 2^blkszbits (superblocco + 12)
SB=$((INIZIO * 512 + 1024))
[ "$(od -An -tx4 -j$SB -N4 "$IMG" | tr -d ' ')" = e0f5e1e2 ] || { echo "la seconda partizione non e' erofs" >&2; exit 1; }
BITS=$(od -An -tu1 -j$((SB + 12)) -N1 "$IMG" | tr -d ' ')
BLOCCHI=$(od -An -tu4 -j$((SB + 36)) -N4 "$IMG" | tr -d ' ')
BYTE=$((BLOCCHI << BITS))
[ "$BYTE" -le $((SETTORI * 512)) ] || { echo "erofs piu' grande della partizione" >&2; exit 1; }
dd if="$IMG" of="$D/sistema.img" bs=4096 skip=$((INIZIO * 512 / 4096)) count=$((BYTE / 4096)) status=none
# resurgo.vivo=file:<uuid di C:>:<percorso>. l'uuid di ntfs lo da' grub (16 cifre esadecimali, minuscole).
# col bios si arriva qui dal menu di windows e si parte subito; con uefi grub e' la prima voce e mostra
# anche windows. col bios avvio.img e' gia' aperto (vedi sotto)
cat > "$L/grub.cfg" <<'EOF'
probe --fs-uuid --set=uuid $root
set default=0
if [ "$grub_platform" = efi ]; then set timeout=5; else set timeout=0; fi
menuentry "Resurgo" {
	if ! test -e (avvio)/vmlinuz; then loopback avvio /Resurgo/avvio.img; fi
	linux (avvio)/vmlinuz resurgo.vivo=file:$uuid:/Resurgo/sistema.img modules=erofs panic=10 console=ttyS0,115200 console=tty1 quiet psi=1
	initrd (avvio)/initramfs
}
if [ "$grub_platform" = efi ]; then
	menuentry "Windows" {
		search --no-floppy --file /EFI/Microsoft/Boot/bootmgfw.efi --set=root
		chainloader /EFI/Microsoft/Boot/bootmgfw.efi
	}
fi
EOF
cp "$L/grub.cfg" "$D/grub.cfg"

# avvio.img: kernel e initramfs dalla partizione AVVIO (la prima, a 1 MiB), e per il bios grub.cfg e i moduli di grub
mcopy -n -i "$IMG@@1M" ::/A/vmlinuz ::/A/initramfs "$L/"
mkdir -p "$L/grub/i386-pc"
cp /usr/lib/grub/i386-pc/*.mod /usr/lib/grub/i386-pc/*.lst "$L/grub/i386-pc/"
cp "$L/grub.cfg" "$L/grub/"
K=$(( $(du -sk "$L/vmlinuz" "$L/initramfs" "$L/grub" | awk '{s += $1} END {print s}') + 4096 ))
mkfs.vfat -C -n RESURGO "$D/avvio.img" $K >/dev/null
mcopy -s -i "$D/avvio.img" "$L/vmlinuz" "$L/initramfs" "$L/grub" ::/

# bios: il menu di windows carica resurgo.ldr come un settore di avvio, e bootmgr ne accetta solo uno piccolo
# (con 150 KB dice 0xc000007b): core.img ha dentro solo quanto serve per aprire avvio.img da ntfs, il resto
# (normal, linux...) lo legge da avvio.img, mai da ntfs (grub 2.14 sbaglia le letture piccole, vedi prova-vivo.sh)
printf 'search --no-floppy --file /Resurgo/avvio.img --set=root\nloopback avvio /Resurgo/avvio.img\nset prefix=(avvio)/grub\n' > "$L/primo-bios.cfg"
grub-mkimage -O i386-pc -o "$L/core.img" -c "$L/primo-bios.cfg" -p /grub biosdisk part_msdos part_gpt ntfs fat loopback search
cat /usr/lib/grub/i386-pc/lnxboot.img "$L/core.img" > "$D/resurgo.ldr"
# uefi: grub con tutti i moduli dentro, cerca C:\Resurgo e legge grub.cfg da li'
printf 'search --no-floppy --file /Resurgo/sistema.img --set=root\nset prefix=($root)/Resurgo\nconfigfile ($root)/Resurgo/grub.cfg\n' > "$L/primo.cfg"
grub-mkstandalone -O $EFI -o "$D/$FILE_EFI" "boot/grub/grub.cfg=$L/primo.cfg"
printf 'arch=%s\nversione=%s\n' "$ARCH" "${RESURGO_VERSIONE:-1}" > "$D/versione.txt"

# il programma
cp "$QUI/../windows/Installa Resurgo.cmd" "$QUI/../windows/installa.ps1" "$QUI/../windows/pulisci.ps1" "$QUI/../windows/LEGGIMI.txt" "$D/"
cp "$QUI/../brand/logo/favicon.ico" "$D/resurgo.ico"
echo "fatto: $D ($(du -sm "$D" | cut -f1) MB)"
