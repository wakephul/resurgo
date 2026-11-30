#!/bin/sh
# prepara il programma per windows a partire da un disco costruito da costruisci.sh:
#   docker run --rm -v "$PWD":/resurgo -v "$PWD/out":/out alpine:3.24 /resurgo/build/pacchetto-windows.sh x86_64
# (x86 in un container i386/alpine:3.24, come costruisci.sh)
# esce con /out/windows-<arch>/: il programma (windows/) e, nella stessa cartella, i file di resurgo:
#   sistema.img   la partizione sistemaA del disco (erofs)
#   vmlinuz, initramfs   da AVVIO/A
#   resurgo.ldr   grub per il bios: lnxboot.img + core.img, lo carica il menu di windows (bootsector)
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
apk add -q --no-cache grub grub-bios grub-efi mtools >/dev/null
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
# kernel e initramfs dalla partizione AVVIO (la prima, a 1 MiB)
mcopy -n -i "$IMG@@1M" ::/A/vmlinuz ::/A/initramfs "$D/"

# grub cerca C:\Resurgo\sistema.img su tutti i dischi e legge grub.cfg da li'
printf 'search --no-floppy --file /Resurgo/sistema.img --set=root\nset prefix=($root)/Resurgo\nconfigfile ($root)/Resurgo/grub.cfg\n' > "$L/primo.cfg"
grub-mkimage -O i386-pc -o "$L/core.img" -c "$L/primo.cfg" -p /Resurgo \
	biosdisk part_msdos part_gpt ntfs fat search search_fs_file configfile normal linux probe echo test
cat /usr/lib/grub/i386-pc/lnxboot.img "$L/core.img" > "$D/resurgo.ldr"
grub-mkstandalone -O $EFI -o "$D/$FILE_EFI" "boot/grub/grub.cfg=$L/primo.cfg"

# resurgo.vivo=file:<uuid di C:>:<percorso>. l'uuid di ntfs lo da' grub (16 cifre esadecimali, minuscole).
# col bios si arriva qui dal menu di windows e si parte subito; con uefi grub e' la prima voce e mostra
# anche windows
cat > "$D/grub.cfg" <<'EOF'
probe --fs-uuid --set=uuid $root
set default=0
if [ "$grub_platform" = efi ]; then set timeout=5; else set timeout=0; fi
menuentry "Resurgo" {
	linux /Resurgo/vmlinuz resurgo.vivo=file:$uuid:/Resurgo/sistema.img rootfstype=erofs ro modules=erofs panic=10 console=ttyS0,115200 console=tty1 quiet psi=1
	initrd /Resurgo/initramfs
}
if [ "$grub_platform" = efi ]; then
	menuentry "Windows" {
		search --no-floppy --file /EFI/Microsoft/Boot/bootmgfw.efi --set=root
		chainloader /EFI/Microsoft/Boot/bootmgfw.efi
	}
fi
EOF
printf 'arch=%s\nversione=%s\n' "$ARCH" "${RESURGO_VERSIONE:-1}" > "$D/versione.txt"

# il programma
cp "$QUI/../windows/Installa Resurgo.cmd" "$QUI/../windows/installa.ps1" "$QUI/../windows/pulisci.ps1" "$QUI/../windows/LEGGIMI.txt" "$D/"
cp "$QUI/../brand/logo/favicon.ico" "$D/resurgo.ico"
echo "fatto: $D ($(du -sm "$D" | cut -f1) MB)"
