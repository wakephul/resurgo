#!/bin/sh
# costruisce resurgo per un'architettura: il disco completo da installare e l'aggiornamento firmato.
#   docker run --rm -v "$PWD":/resurgo -v "$PWD/out":/out -v "$PWD/out/repo/resurgo":/repo:ro \
#     -v "$HOME/.resurgo-chiavi":/chiavi:ro alpine:3.24 /resurgo/build/costruisci.sh x86_64
# x86 e x86_64 si costruiscono su un host x86_64, aarch64 su un host arm (per esempio il mac).
#
# il disco ha quattro partizioni:
#   1 AVVIO      fat: grub, la sua configurazione e grubenv (quale sistema avviare, se in prova)
#   2 sistemaA   ext4 in sola lettura: il sistema con il suo kernel
#   3 sistemaB   ext4 in sola lettura: l'altra versione (vuota finche' non arriva un aggiornamento)
#   4 dati       ext4: /var, con dentro le case degli utenti (/home punta a /var/home)
#
# esce con:
#   /out/resurgo-<arch>[-prova][-nome].img          disco completo
#   /out/aggiornamento-<arch>-<versione>/           sistema.img.zst, manifesto, manifesto.firma
#                                                   (da pubblicare con build/prepara-rilascio.sh)
#
# variabili: RESURGO_VERSIONE (numero, default 1), MANTICE=0, PROVA=nome, DNS=ricorsivo, SPAZIO_MB,
#            LINGUA=it|en|fr|es|de|pt (quella di partenza, finche' la persona non ne sceglie un'altra),
#            ROTTA=1 (versione volutamente guasta, senza desktop: serve a provare il ritorno indietro)
set -eu

ARCH=${1:?"architettura: x86, x86_64 o aarch64"}
VERSIONE_ALPINE=v3.24
MIRROR=https://dl-cdn.alpinelinux.org/alpine
QUI=$(cd "$(dirname "$0")" && pwd)
OUT=${OUT:-/out}
LAVORO=/tmp/resurgo-$ARCH
R=$LAVORO/radice
UTENTE=resurgo
RESURGO_VERSIONE=${RESURGO_VERSIONE:-1}

# KERNEL: la variante del kernel. sui pc lts, con i driver per l'hardware vero (dischi, schede video, wi-fi);
# KERNEL=virt fa un'immagine solo per macchine virtuali, piu' piccola. riscv64 non ha linux-virt in alpine.
# aarch64 e armv7 per ora restano su virt: per le schede vere (raspberry pi) servira' il loro kernel
case $ARCH in
	x86|x86_64) KERNEL=${KERNEL:-lts} ;;
	riscv64) KERNEL=lts ;;
	*) KERNEL=${KERNEL:-virt} ;;
esac
case $ARCH in
	# sui pc grub per il bios nel buco dopo l'mbr e, nella stessa partizione AVVIO, grub per uefi:
	# la stessa chiavetta parte su un pc del 2006 e su uno del 2015
	x86_64) AVVIO=bios; SERIALE=ttyS0; ATTREZZI="grub grub-bios grub-efi"; GRUB_EFI=x86_64-efi; FILE_EFI=BOOTX64.EFI ;;
	x86) AVVIO=bios; SERIALE=ttyS0; ATTREZZI="grub grub-bios grub-efi"; GRUB_EFI=i386-efi; FILE_EFI=BOOTIA32.EFI ;;
	aarch64) AVVIO=uefi; SERIALE=ttyAMA0; ATTREZZI="grub grub-efi"; GRUB_EFI=arm64-efi; FILE_EFI=BOOTAA64.EFI ;;
	armv7) AVVIO=uefi; SERIALE=ttyAMA0; ATTREZZI="grub grub-efi"; GRUB_EFI=arm-efi; FILE_EFI=BOOTARM.EFI ;;
	riscv64) AVVIO=uefi; SERIALE=ttyS0; ATTREZZI="grub grub-efi"; GRUB_EFI=riscv64-efi; FILE_EFI=BOOTRISCV64.EFI ;;
	*) echo "architettura non supportata: $ARCH" >&2; exit 1 ;;
esac
# SERIALE=hvc0 per le prove nell'app per mac: Virtualization.framework ha solo la console virtio
SERIALE=${SERIALE_PROVA:-$SERIALE}
# le architetture non x86 vanno costruite in un container della stessa architettura (aarch64 nativo sul mac,
# armv7 e riscv64 con l'emulazione di docker sul mac: mai emulazione registrata sui server)
case $ARCH in
	aarch64|armv7|riscv64)
		if [ "$(apk --print-arch)" != "$ARCH" ]; then echo "$ARCH va costruita in un container $ARCH" >&2; exit 1; fi ;;
esac

# attrezzi per fare l'immagine (girano sull'host del container, non nella radice)
apk add -q --no-cache e2fsprogs e2fsprogs-extra erofs-utils dosfstools mtools sfdisk zstd openssl kmod pax-utils mkinitfs $ATTREZZI >/dev/null

rm -rf "$LAVORO"
mkdir -p "$R/etc/apk/keys" "$OUT"
# una build fallita non deve lasciare in giro il disco vecchio con lo stesso nome
rm -f "$OUT/resurgo-$ARCH${PROVA:+-$PROVA}${NOME:+-$NOME}.img"
cp /usr/share/apk/keys/*.pub "$R/etc/apk/keys/"
printf '%s\n' "$MIRROR/$VERSIONE_ALPINE/main" "$MIRROR/$VERSIONE_ALPINE/community" > "$R/etc/apk/repositories"

# repository nostro (mesa senza llvm, mantice, favilla): va per primo e i suoi pacchetti vincono per versione
REPO=${REPO:-/repo}
if [ -f "$REPO/$ARCH/APKINDEX.tar.gz" ]; then
	cp "$REPO/resurgo.rsa.pub" "$R/etc/apk/keys/"
	sed -i "1i $REPO" "$R/etc/apk/repositories"
else
	echo "attenzione: manca $REPO/$ARCH, uso mesa di alpine (con llvm)" >&2
fi

# l'initramfs porta solo i driver per arrivare al disco: sata e ide, usb (la chiavetta), nvme, schede sd,
# virtio, e erofs per il sistema. i driver video (kms) si caricano dopo, dal sistema: dentro l'initramfs
# lo gonfiavano a 170 MB.
# in piu', per partire da un file (ntfs o fat, dal programma per windows) o dalla rete (nbd): le schede di rete
# via cavo, dhcp, nbd-client e il pezzo nostro dell'init (initramfs-vivo, vedi sotto)
mkdir -p "$R/etc/mkinitfs/features.d"
echo 'features="ata base dhcp erofs ext4 mmc nbd network nvme resurgo scsi usb virtio"' > "$R/etc/mkinitfs/mkinitfs.conf"
echo 'kernel/fs/erofs' > "$R/etc/mkinitfs/features.d/erofs.modules"
printf '%s\n' kernel/fs/ntfs3 kernel/fs/fat 'kernel/fs/nls/nls_cp437.ko*' 'kernel/fs/nls/nls_iso8859-1.ko*' \
	'kernel/fs/nls/nls_utf8.ko*' > "$R/etc/mkinitfs/features.d/resurgo.modules"
echo /usr/share/resurgo/initramfs-vivo > "$R/etc/mkinitfs/features.d/resurgo.files"
install -Dm644 "$QUI/sistema/initramfs-vivo" "$R/usr/share/resurgo/initramfs-vivo"

# pacchetti: base, kernel, desktop minimo, e gli attrezzi per gli aggiornamenti
apk --root "$R" --arch "$ARCH" add --initdb --no-cache -q \
	alpine-base linux-$KERNEL eudev seatd labwc foot font-dejavu unbound ca-certificates hicolor-icon-theme \
	iwd dbus wireless-regdb \
	zstd openssl e2fsprogs e2fsprogs-extra sfdisk partx \
	nbd-client nbd dnsmasq \
	blkid dosfstools ntfs-3g ntfs-3g-progs efibootmgr \
	pipewire wireplumber pipewire-pulse pipewire-alsa alsa-ucm-conf bluez pipewire-spa-bluez \
	usbmuxd usbmuxd-udev \
	$(cat "$QUI/pacchetti.txt" 2>/dev/null || true)
# kernel lts: via i moduli che su un pc vecchio non servono, e il firmware solo per le schede di quegli anni
if [ "$KERNEL" = lts ]; then
	K=$(ls "$R/lib/modules")
	M="$R/lib/modules/$K/kernel"
	# infiniband, tv e schede di acquisizione (delle webcam restano solo quelle usb, uvc, per le videochiamate
	# con firefox o librewolf: circa 0,6 MB), macchine virtuali altrui, schede amd dal 2014 (amdgpu) e intel xe, filesystem da server,
	# schede di rete e dischi da server (10-100 Gbit, fibre channel, target scsi)
	find "$M/drivers/media" -mindepth 1 -maxdepth 1 ! -name usb ! -name common ! -name v4l2-core ! -name mc -exec rm -rf {} +
	find "$M/drivers/media/usb" -mindepth 1 -maxdepth 1 ! -name uvc -exec rm -rf {} +
	find "$M/drivers/media/common" -mindepth 1 -maxdepth 1 ! -name videobuf2 ! -name 'uvc.ko*' -exec rm -rf {} +
	rm -rf "$M/drivers/infiniband" "$M/drivers/xen" "$M/drivers/vfio" "$M/drivers/vdpa" \
		"$M/drivers/vhost" "$M/drivers/iio" "$M/drivers/gpu/drm/amd" "$M/drivers/gpu/drm/xe" \
		"$M/fs/btrfs" "$M/fs/xfs" "$M/fs/ocfs2" "$M/fs/gfs2" "$M/fs/ceph" "$M/fs/jfs" "$M/fs/nilfs2" "$M/fs/orangefs" \
		"$M/fs/dlm" "$M/fs/bcachefs" "$M/net/ceph" "$M/net/rds" "$M/net/sunrpc/xprtrdma" \
		"$M/drivers/net/ethernet/mellanox" "$M/drivers/net/ethernet/qlogic" "$M/drivers/net/ethernet/chelsio" \
		"$M/drivers/net/ethernet/sfc" "$M/drivers/scsi/qla2xxx" "$M/drivers/scsi/lpfc" "$M/drivers/target"
	depmod -b "$R" "$K"
	if [ "$ARCH" = x86 ] || [ "$ARCH" = x86_64 ]; then
		# radeon (ati fino al 2013), realtek per cavo e wi-fi, broadcom, atheros usb, wi-fi intel fino al 2015,
		# bluetooth atheros (ar3011, ar3012) e realtek. niente amdgpu, nvidia, i915 (le intel vecchie non vogliono
		# firmware): sono le schede nuove
		apk --root "$R" --arch "$ARCH" add --no-cache -q linux-firmware-radeon linux-firmware-rtl_nic \
			linux-firmware-rtlwifi linux-firmware-brcm linux-firmware-ath9k_htc linux-firmware-intel \
			linux-firmware-ar3k linux-firmware-rtl_bt linux-firmware-other
		# di other (7 MB) serve solo ath3k-1.fw, dell'ar3011: resta nel registro di apk senza gli altri file
		apk --root "$R" info -L linux-firmware-other | grep -v '/ath3k-1\.fw' | (cd "$R" && xargs rm -f)
		# del bluetooth realtek via i chip dal 2018 in poi (8822c, 8851, 8852, 8922)
		rm -f "$R"/lib/firmware/rtl_bt/rtl8822c* "$R"/lib/firmware/rtl_bt/rtl885* "$R"/lib/firmware/rtl_bt/rtl8922*
		# radeon si porta dietro il firmware amdgpu (27 MB), che senza il modulo amdgpu non serve. 48 file di
		# radeon sono collegamenti dentro amdgpu: diventano file veri, poi amdgpu va via. resta nel registro di
		# apk (radeon lo vuole come dipendenza), senza i suoi file
		find "$R/lib/firmware/radeon" -type l | while read -r l; do
			case $(readlink "$l") in ../amdgpu/*) cp -L "$l" "$l.vero" && mv "$l.vero" "$l" ;; esac
		done
		rm -rf "$R/lib/firmware/amdgpu"
		F="$R/lib/firmware/intel"
		# restano anche il bluetooth delle schede wi-fi intel 7260-8265 (ibt) e l'audio dei bay trail,
		# cherry trail e broadwell (sst, catpt), che senza firmware stanno zitti
		find "$F" -mindepth 1 -maxdepth 1 ! -name iwlwifi ! -name 'ibt-11-5.*' ! -name 'ibt-12-16.*' ! -name 'ibt-hw-37.*' \
			! -name 'fw_sst_*' ! -name 'IntcSST2.bin*' ! -name catpt -exec rm -rf {} +
		find "$F/iwlwifi" -type f | grep -v -E '/iwlwifi-(100|105|135|1000|2000|2030|3160|3945|4965|5000|5150|6000|6000g2a|6000g2b|6050|7260|7265|7265D|8000C|8265)-' | xargs rm -f
		# i collegamenti rimasti senza file (busybox find non ha -xtype)
		find "$R/lib/firmware" -type l | while read -r l; do [ -e "$l" ] || rm -f "$l"; done
	fi
fi

# di grub nel sistema servono grub-editenv e, per l'installatore, grub-mkimage coi moduli per bios e uefi:
# senza i suoi script, che proverebbero a configurare il disco del container
apk --root "$R" --arch "$ARCH" add --no-cache --no-scripts -q $ATTREZZI

# la shell (pannello, menu, impostazioni, benvenuto, tema): dal repository nostro
apk --root "$R" --arch "$ARCH" add --no-cache -q resurgo-shell

# mantice regola il sistema all'avvio; MANTICE=0 lo toglie (serve per i confronti)
MANTICE=${MANTICE:-1}
if [ "$MANTICE" = 1 ]; then
	apk --root "$R" --arch "$ARCH" add --no-cache -q mantice
fi

# i programmi: favilla (il browser), pcmanfm per i file, swaybg per lo sfondo. con le traduzioni dei
# programmi non nostri (gtk, glib, webkit, pcmanfm), di cui tengo solo le lingue che si possono scegliere
# (shell/lingua.h; l'inglese e' gia' nei programmi): circa 2,3 MB, tutte le altre sarebbero 40 MB.
# en resta: dentro ci sono resurgo.mo e favilla.mo, quelli di gtk e degli altri li' sono quasi vuoti
# musl-locales (200 KB) da' i nomi dei giorni e dei mesi nella lingua scelta (date di pcmanfm e gtk)
apk --root "$R" --arch "$ARCH" add --no-cache -q favilla pcmanfm swaybg musl-locales \
	gtk+3.0-lang glib-lang webkit2gtk-4.1-lang pcmanfm-lang libfm-lang gst-plugins-good
find "$R/usr/share/locale" -mindepth 1 -maxdepth 1 -type d ! -name it ! -name en ! -name fr ! -name es ! -name de ! -name pt -exec rm -rf {} +
# webkit suona con autoaudiosink, che sta in gst-plugins-good: di quel pacchetto restano lui, pulsesink (che porta
# il suono a pipewire-pulse) e quelli che aprono l'audio delle pagine: mp4/m4a, webm/mkv, mp3, wav, i tag id3 e le
# radio (icy). l'aac lo decodifica faad, che sta in bad. gli altri plugin e le loro librerie vanno via qui sotto
apk --root "$R" info -L gst-plugins-good | grep 'gstreamer-1.0/.*\.so$' \
	| grep -v -E 'autodetect|pulseaudio|isomp4|matroska|audioparsers|mpg123|wavparse|id3demux|icydemux' | (cd "$R" && xargs rm -f)
# pipewire: niente telecamere (libcamera si porta dietro la grafica; firefox e librewolf aprono /dev/video* da soli)
# e niente audio in rete (roc)
rm -rf "$R/usr/lib/spa-0.2/libcamera" "$R/usr/lib/spa-0.2/v4l2" "$R/usr/lib/libcamera" "$R/usr/libexec/libcamera" \
	"$R"/usr/lib/pipewire-0.3/libpipewire-module-roc-*.so
# webkit si porta dietro gstreamer con tutti i plugin. via quelli che codificano video (servono per registrare,
# non per guardare), quelli per telefonia e streaming da studio, e gli attrezzi di directfb. poi le loro
# librerie, se non le usa nessun altro. sono circa 35 MB
G="$R/usr/lib/gstreamer-1.0"
for p in x265 svtav1 openh264 srt srtp spandsp fdkaac openal dfbvideosink x264 rtmp2; do rm -f "$G/libgst$p.so"; done
rm -f "$R"/usr/bin/dfb*
for l in "$R"/usr/lib/libx265.so* "$R"/usr/lib/libSvtAv1Enc.so* "$R"/usr/lib/libopenh264.so* "$R"/usr/lib/libsrt.so* \
	"$R"/usr/lib/libsrtp2.so* "$R"/usr/lib/libspandsp.so* "$R"/usr/lib/libfdk-aac.so* "$R"/usr/lib/libdirectfb*.so* \
	"$R"/usr/lib/libfusion*.so* "$R"/usr/lib/libdirect-*.so* "$R"/usr/lib/libcamera.so* "$R"/usr/lib/libcamera-base.so* "$R"/usr/lib/libpisp.so* \
	"$R"/usr/lib/libroc.so* "$R"/usr/lib/libvpx.so* "$R"/usr/lib/libdv.so* "$R"/usr/lib/libavc1394.so* "$R"/usr/lib/librom1394.so* \
	"$R"/usr/lib/libiec61883.so* "$R"/usr/lib/libopencore-amr*.so* "$R"/usr/lib/libshout.so* "$R"/usr/lib/libtag.so* \
	"$R"/usr/lib/libwavpack.so* "$R"/usr/lib/libspeex.so*; do
	[ -f "$l" ] && [ ! -L "$l" ] || continue
	nome=$(scanelf -BqS -F '%S#F' "$l")
	if [ -n "$nome" ] && ! scanelf -RBq -F '%n#F' "$R/usr" "$R/lib" | tr ',' '\n' | grep -qx "$nome"; then
		rm -f "$R/usr/lib/$nome" "$l"
	fi
done
# (un collegamento assoluto va controllato dentro la radice, non nel container)
find "$R/usr/lib" -maxdepth 1 -type l | while read -r l; do
	t=$(readlink "$l"); case $t in /*) [ -e "$R$t" ] ;; *) [ -e "$l" ] ;; esac || rm -f "$l"
done
# controllo: ogni libreria chiesta da un programma deve esserci ancora
MANCANO=$(scanelf -RBq -F '%n#F' "$R/usr" "$R/lib" | tr ',' '\n' | sort -u | while read -r n; do
	[ -e "$R/usr/lib/$n" ] || [ -e "$R/lib/$n" ] || [ -n "$(find "$R/usr/lib" -name "$n" | head -1)" ] || echo "$n"; done)
if [ -n "$MANCANO" ]; then echo "librerie mancanti dopo la potatura: $MANCANO" >&2; exit 1; fi

# immagine di prova: PROVA=nome aggiunge lo script build/prova/misura-nome, che parte da solo col desktop,
# e build/prova/nome.start se c'e' (parte come root all'avvio)
PROVA=${PROVA:-}
DNS=${DNS:-cifrato}

# il repository locale non esiste sulla macchina installata. e sul computer i pacchetti di alpine (per i
# programmi in piu') arrivano dal primo specchio di resurgo-programmi, di una rete della ricerca, non dalla cdn
sed -i "\|^$REPO\$|d" "$R/etc/apk/repositories"
sed -i "s|^$MIRROR/|$(grep -v '^#' "$QUI/sistema/programmi-specchi" | head -n 1)/|" "$R/etc/apk/repositories"
if ls "$R"/usr/lib/libLLVM* >/dev/null 2>&1; then echo "attenzione: llvm e' finito nell'immagine" >&2; fi

# servizi: link diretti invece di rc-update, cosi' non serve eseguire nulla nella radice
servizio() { mkdir -p "$R/etc/runlevels/$1"; ln -sf "/etc/init.d/$2" "$R/etc/runlevels/$1/$2"; }
for s in devfs dmesg udev udev-trigger udev-settle resurgo-dischi; do servizio sysinit $s; done
for s in root localmount modules sysctl hostname bootmisc syslog networking resurgo-programmi; do servizio boot $s; done
if [ "$MANTICE" = 1 ]; then servizio boot mantice; servizio default earlyoom; servizio default mantice-sorveglia; fi
for s in dbus iwd seatd acpid resurgo-ora unbound resurgo-dns resurgo-spazio resurgo-avvio resurgo-rapporto resurgo-aggiornamenti resurgo-stampanti resurgo-rete-cavo; do servizio default $s; done
for s in mount-ro killprocs; do servizio shutdown $s; done
# bluetooth: in nessun runlevel. parte solo quando compare un adattatore: lo dice udev a openrc (hotplug);
# se succede all'inizio dell'avvio openrc lo rimanda al runlevel dopo. senza adattatore niente bluetoothd
echo 'rc_hotplug="bluetooth"' >> "$R/etc/rc.conf"
mkdir -p "$R/etc/udev/rules.d"
echo 'ACTION=="add", SUBSYSTEM=="bluetooth", ENV{DEVTYPE}=="host", ENV{IN_HOTPLUG}="1", RUN+="/etc/init.d/bluetooth --quiet start"' \
	> "$R/etc/udev/rules.d/90-resurgo-bluetooth.rules"
# chiavette, dischi esterni e schede sd: resurgo-dispositivi li monta in /run/media e il pannello li mostra.
# staccato da udev (setsid, in fondo): ntfs-3g resta acceso finche' il disco e' montato. e i telefoni (mtp,
# programma Telefoni del catalogo): 69-libmtp.rules li riconosce, qui diventano dell'utente (seatd non lo fa)
printf '%s\n' \
	'ACTION=="add|remove", SUBSYSTEM=="block", RUN+="/bin/sh -c '"'"'setsid /usr/sbin/resurgo-dispositivi udev </dev/null >/dev/null 2>&1 &'"'"'"' \
	'ACTION=="add|bind", SUBSYSTEM=="usb", ENV{ID_MTP_DEVICE}=="1", GROUP="'"$UTENTE"'", MODE="0660"' \
	> "$R/etc/udev/rules.d/90-resurgo-dispositivi.rules"
install -Dm755 "$QUI/sistema/resurgo-dispositivi" "$R/usr/sbin/resurgo-dispositivi"
printf '# il pannello toglie in sicurezza un disco (resurgo-dispositivi controlla il nome)\npermit nopass :resurgo cmd /usr/sbin/resurgo-dispositivi\n' > "$LAVORO/doas-dispositivi"
install -Dm400 "$LAVORO/doas-dispositivi" "$R/etc/doas.d/resurgo-dispositivi.conf"

echo resurgo > "$R/etc/hostname"
printf '127.0.0.1\tresurgo localhost\n::1\t\tresurgo localhost\n' > "$R/etc/hosts"
echo "$RESURGO_VERSIONE" > "$R/etc/resurgo-versione"
# la lingua di partenza: la leggono la sessione (sessione.sh), le finestre (lingua.h) e resurgo-testo
mkdir -p "$R/etc/resurgo" && echo "${LINGUA:-it}" > "$R/etc/resurgo/lingua"

# dns: unbound locale, cifrato verso quad9 (dns-over-tls), con i domini di pubblicita' e tracciamento bloccati.
# dhcp non deve sovrascrivere resolv.conf
mkdir -p "$R/etc/udhcpc"
# i dns della rete vanno da parte, per resurgo-dns
echo 'RESOLV_CONF="/run/dns-rete"' > "$R/etc/udhcpc/udhcpc.conf"
echo "nameserver 127.0.0.1" > "$R/etc/resolv.conf"
{
	printf 'server:\n\tinterface: 127.0.0.1\n\taccess-control: 127.0.0.0/8 allow\n'
	printf '\thide-identity: yes\n\thide-version: yes\n\tqname-minimisation: yes\n'
	printf '\ttls-cert-bundle: /etc/ssl/certs/ca-certificates.crt\n'
	# ponytail: dnssec ancora spento (serve l'ancora di fiducia scrivibile, in /var), da aggiungere
	printf '\tmodule-config: "iterator"\n'
	if [ -f "$R/usr/share/favilla/dns-blocco.conf" ]; then printf '\tinclude: /usr/share/favilla/dns-blocco.conf\n'; fi
	# DNS=ricorsivo: unbound chiede da solo ai server radice, in chiaro. serve sulle reti che bloccano il dns
	# cifrato (quella del .51 chiude sia la 853 sia il dns su https). ponytail: la scelta automatica tra le due
	# modalita' la fara' mantice; per ora si decide quando si costruisce l'immagine.
	if [ "$DNS" = cifrato ]; then
		printf 'forward-zone:\n\tname: "."\n\tforward-tls-upstream: yes\n'
		printf '\tforward-addr: 9.9.9.9@853#dns.quad9.net\n\tforward-addr: 149.112.112.112@853#dns.quad9.net\n'
	fi
	# resurgo-dns cambia i server con unbound-control, solo da questa macchina
	printf 'remote-control:\n\tcontrol-enable: yes\n\tcontrol-interface: /run/unbound.ctl\n'
} > "$R/etc/unbound/unbound.conf"
# la prova del dns cifrato di resurgo-dns, da parte, senza toccare unbound
printf 'server:\n\ttls-cert-bundle: /etc/ssl/certs/ca-certificates.crt\nforward-zone:\n\tname: "."\n\tforward-tls-upstream: yes\n\tforward-addr: 9.9.9.9@853#dns.quad9.net\n\tforward-addr: 149.112.112.112@853#dns.quad9.net\n' > "$R/etc/unbound/prova-cifrato.conf"
install -Dm755 "$QUI/sistema/resurgo-dns" "$R/usr/sbin/resurgo-dns"
install -Dm755 "$QUI/sistema/resurgo-dns.initd" "$R/etc/init.d/resurgo-dns"
install -Dm755 "$QUI/sistema/resolvconf" "$R/sbin/resolvconf"
# l'ora da internet (ntpd di busybox) e salvata tra un avvio e l'altro: sui pc con la pila scarica
install -Dm755 "$QUI/sistema/resurgo-ora" "$R/usr/sbin/resurgo-ora"
install -Dm755 "$QUI/sistema/resurgo-ora.initd" "$R/etc/init.d/resurgo-ora"

# rete via cavo con dhcp
mkdir -p "$R/etc/network"
printf 'auto lo\niface lo inet loopback\n\nauto eth0\niface eth0 inet dhcp\n' > "$R/etc/network/interfaces"
# wi-fi con iwd: fa da solo anche il dhcp, il dns resta a unbound (resolv.conf e' nel sistema in sola lettura);
# i dns della rete li passa a /sbin/resolvconf, che li mette da parte per resurgo-dns.
# le reti salvate finiscono in /var/lib/iwd, nella partizione dati. l'utente entra in iwd dal gruppo netdev.
# ogni rete vede un indirizzo mac suo, non quello della scheda. e iwd non scrive nel registro di sistema:
# ci metterebbe nome e bssid di ogni rete a cui ci si collega, cioe' dove e' stato il computer
printf '[General]\nEnableNetworkConfiguration=true\nAddressRandomization=network\n\n[Network]\nNameResolvingService=resolvconf\n' > "$R/etc/iwd/main.conf"
echo 'error_logger=""' > "$R/etc/conf.d/iwd"

# aggiornamenti: lo strumento, il servizio che conferma l'avvio, la chiave pubblica per le firme
install -Dm755 "$QUI/sistema/resurgo-aggiorna" "$R/usr/sbin/resurgo-aggiorna"
install -Dm755 "$QUI/sistema/resurgo-avvio.initd" "$R/etc/init.d/resurgo-avvio"
install -Dm755 "$QUI/sistema/resurgo-spazio.initd" "$R/etc/init.d/resurgo-spazio"
install -Dm755 "$QUI/sistema/resurgo-rapporto" "$R/usr/sbin/resurgo-rapporto"
install -Dm755 "$QUI/sistema/resurgo-rapporto.initd" "$R/etc/init.d/resurgo-rapporto"
install -Dm644 /chiavi/resurgo.rsa.pub "$R/usr/share/resurgo/chiave-aggiornamenti.pub"
# e da internet: una volta al giorno il servizio, quando si vuole il pulsante delle impostazioni (via doas)
install -Dm755 "$QUI/sistema/resurgo-scarica-aggiornamento" "$R/usr/sbin/resurgo-scarica-aggiornamento"
install -Dm755 "$QUI/sistema/resurgo-aggiornamenti.initd" "$R/etc/init.d/resurgo-aggiornamenti"
install -Dm644 "$QUI/sistema/aggiornamenti" "$R/etc/resurgo/aggiornamenti"
printf '# le impostazioni cercano gli aggiornamenti adesso\npermit nopass setenv { LANG } :resurgo cmd /usr/sbin/resurgo-scarica-aggiornamento args cerca\n' > "$LAVORO/doas-aggiornamenti"
install -Dm400 "$LAVORO/doas-aggiornamenti" "$R/etc/doas.d/resurgo-aggiornamenti.conf"
# condividere il sistema in rete, per installarlo su altri pc (resurgo-condividi). grub per l'avvio da rete
# lo fa lui quando parte, coi moduli di grub del sistema e l'indirizzo di questo pc dentro
install -Dm755 "$QUI/sistema/resurgo-condividi" "$R/usr/sbin/resurgo-condividi"
install -Dm755 "$QUI/sistema/resurgo-condividi.initd" "$R/etc/init.d/resurgo-condividi"
# l'installatore: il motore, le partizioni di questo resurgo trovate per uuid, il permesso per la finestra
install -Dm755 "$QUI/sistema/resurgo-installa-disco" "$R/usr/sbin/resurgo-installa-disco"
install -Dm755 "$QUI/sistema/resurgo-dischi.initd" "$R/etc/init.d/resurgo-dischi"
printf '# la finestra dell installatore chiede tutto al motore\npermit nopass setenv { LANG } :resurgo cmd /usr/sbin/resurgo-installa-disco\n' > "$LAVORO/doas-installa"
install -Dm400 "$LAVORO/doas-installa" "$R/etc/doas.d/resurgo-installa.conf"
# i programmi in piu': lo strumento, il servizio che li mostra all'avvio, il catalogo, gli specchi di alpine,
# le regole di firefox. le impostazioni lo chiamano con doas, una regola per ogni comando esatto
install -Dm755 "$QUI/sistema/resurgo-programmi" "$R/usr/sbin/resurgo-programmi"
install -Dm644 "$QUI/sistema/sessione.sh" "$R/etc/profile.d/resurgo.sh"
install -Dm755 "$QUI/sistema/resurgo-programmi.initd" "$R/etc/init.d/resurgo-programmi"
install -Dm644 "$QUI/sistema/programmi-catalogo" "$R/usr/share/resurgo/programmi/catalogo"
install -Dm644 "$QUI/sistema/programmi-specchi" "$R/usr/share/resurgo/programmi/specchi"
install -Dm644 "$QUI/sistema/firefox-policies.json" "$R/usr/share/resurgo/programmi/firefox-policies.json"
# il motore di ricerca di chi non ne ha scelto uno (favilla, impostazioni)
install -Dm644 "$QUI/sistema/ricerca" "$R/etc/resurgo/ricerca"
# i pacchetti nostri per i programmi in piu' che alpine non ha (searxng): un repository dentro l'immagine,
# con l'indice firmato dalla chiave di resurgo (che il sistema ha gia' in /etc/apk/keys)
NOSTRI="$R/usr/share/resurgo/repo/$ARCH"
for p in searxng; do
	for f in "$REPO/$ARCH/$p"-[0-9]*.apk; do
		if [ -f "$f" ]; then mkdir -p "$NOSTRI"; cp "$f" "$NOSTRI/"; fi
	done
done
if [ -d "$NOSTRI" ]; then
	apk add -q --no-cache abuild >/dev/null
	apk index -q --keys-dir "$R/etc/apk/keys" -o "$NOSTRI/APKINDEX.tar.gz" "$NOSTRI"/*.apk
	abuild-sign -q -k /chiavi/resurgo.rsa -p resurgo.rsa.pub "$NOSTRI/APKINDEX.tar.gz"
fi
{
	echo "# le impostazioni installano e tolgono i programmi del catalogo, uno per regola"
	# setenv { LANG }: lo script risponde nella lingua della finestra (resurgo-testo), qui e sotto
	for c in consigliati ripara; do echo "permit nopass setenv { LANG } :resurgo cmd /usr/sbin/resurgo-programmi args $c"; done
	grep -v '^#' "$QUI/sistema/programmi-catalogo" | cut -d'|' -f1 | sort -u | while read -r id; do
		echo "permit nopass setenv { LANG } :resurgo cmd /usr/sbin/resurgo-programmi args installa $id"
		echo "permit nopass setenv { LANG } :resurgo cmd /usr/sbin/resurgo-programmi args togli $id"
	done
} > "$LAVORO/doas-programmi"
install -Dm400 "$LAVORO/doas-programmi" "$R/etc/doas.d/resurgo-programmi.conf"
# le stampanti: cups e avahi arrivano dal catalogo (stampanti), lo script li accende quando servono e il servizio
# all'avvio solo se e' stata aggiunta una stampante. le impostazioni lo chiamano con doas, una regola per comando
install -Dm755 "$QUI/sistema/resurgo-stampanti" "$R/usr/sbin/resurgo-stampanti"
install -Dm755 "$QUI/sistema/resurgo-stampanti.initd" "$R/etc/init.d/resurgo-stampanti"
{
	echo "# le impostazioni cercano e aggiungono le stampanti"
	for c in trova aggiungi spegni; do echo "permit nopass setenv { LANG } :resurgo cmd /usr/sbin/resurgo-stampanti args $c"; done
} > "$LAVORO/doas-stampanti"
install -Dm400 "$LAVORO/doas-stampanti" "$R/etc/doas.d/resurgo-stampanti.conf"
# la sospensione (resurgo-sospendi). acpid di busybox, gia' nel sistema, guarda il coperchio e il tasto di accensione e
# chiama i suoi script (al posto di quello di busybox, che spegneva subito). elogind darebbe lo stesso con 1 MB in
# piu', pam e un'altra gestione delle sessioni accanto a seatd. l'utente sospende con doas, solo senza argomenti
install -Dm755 "$QUI/sistema/resurgo-sospendi" "$R/usr/sbin/resurgo-sospendi"
printf '#!/bin/sh\nexec /usr/sbin/resurgo-sospendi coperchio\n' > "$LAVORO/coperchio"
install -Dm755 "$LAVORO/coperchio" "$R/etc/acpi/LID/00000080"
printf '#!/bin/sh\nexec /usr/sbin/resurgo-sospendi tasto\n' > "$LAVORO/tasto"
install -Dm755 "$LAVORO/tasto" "$R/etc/acpi/PWRF/00000080"
printf '# il menu del pannello, il tasto di sospensione e il pannello dopo i minuti a batteria\npermit nopass :resurgo cmd /usr/sbin/resurgo-sospendi args\n' > "$LAVORO/doas-sospendi"
install -Dm400 "$LAVORO/doas-sospendi" "$R/etc/doas.d/resurgo-sospendi.conf"
# la password per sbloccare lo schermo (resurgo-password-utente): dalle impostazioni con doas, solo senza argomenti,
# la password sullo standard input
install -Dm755 "$QUI/sistema/resurgo-password-utente" "$R/usr/sbin/resurgo-password-utente"
printf '# le impostazioni cambiano la password che sblocca lo schermo\npermit nopass :resurgo cmd /usr/sbin/resurgo-password-utente args\n' > "$LAVORO/doas-password"
install -Dm400 "$LAVORO/doas-password" "$R/etc/doas.d/resurgo-password-utente.conf"
# internet dal telefono col cavo (android e iphone), le schede di rete usb e una seconda scheda col cavo: udev
# chiama resurgo-rete-cavo, che fa partire udhcpc di busybox quando la scheda compare e lo ferma quando sparisce.
# niente senza fili (iwd), ponti e schede finte, niente modem wwan (vogliono modemmanager). l'iphone vuole anche
# usbmuxd (circa 0,7 MB con libimobiledevice), che lo abbina: la regola del pacchetto lo lancia, la nostra
# (stesso nome, in /etc) aspetta che /var sia montata se l'iphone e' gia' attaccato all'accensione
install -Dm755 "$QUI/sistema/resurgo-rete-cavo" "$R/usr/sbin/resurgo-rete-cavo"
# il cavo attaccato a una scheda gia' accesa (eth0 all'avvio senza cavo): il servizio guarda carrier e fa riprovare
# udhcpc subito, invece dei 20 s che aspetta da solo tra un giro e l'altro
install -Dm755 "$QUI/sistema/resurgo-rete-cavo.initd" "$R/etc/init.d/resurgo-rete-cavo"
printf '%s\n' \
	'ACTION=="add", SUBSYSTEM=="net", ATTR{type}=="1", ENV{DEVTYPE}!="wlan|wwan|bridge|vlan|bond", DEVPATH!="*/virtual/*", RUN+="/usr/sbin/resurgo-rete-cavo add %k"' \
	'ACTION=="remove", SUBSYSTEM=="net", RUN+="/usr/sbin/resurgo-rete-cavo remove %k"' \
	> "$R/etc/udev/rules.d/90-resurgo-rete-cavo.rules"
sed 's|RUN+="/usr/sbin/usbmuxd --user usbmux --enable-exit"|RUN+="/usr/sbin/resurgo-rete-cavo iphone"|' \
	"$R/usr/lib/udev/rules.d/39-usbmuxd.rules" > "$R/etc/udev/rules.d/39-usbmuxd.rules"
grep -q resurgo-rete-cavo "$R/etc/udev/rules.d/39-usbmuxd.rules" || { echo "39-usbmuxd.rules e' cambiata" >&2; exit 1; }
# la luce dello schermo dai tasti del portatile (resurgo-luce, nella shell): il file del kernel scrivibile dal gruppo video
echo 'ACTION=="add", SUBSYSTEM=="backlight", RUN+="/bin/chgrp video /sys%p/brightness", RUN+="/bin/chmod g+w /sys%p/brightness"' \
	> "$R/etc/udev/rules.d/90-resurgo-luce.rules"

# configurazione di grub, uguale per tutte le architetture e per i dischi installati (l'installatore la prende
# da /usr/share/resurgo). grubenv dice quale sistema avviare. un sistema nuovo parte "in prova" con tre tentativi:
# se non viene confermato (servizio resurgo-avvio), al quarto avvio grub torna alla versione di prima e lo segna
# in "tornato". root e' gia' AVVIO: l'ha trovata per uuid la configurazione dentro grub (core.img o l'applicazione
# efi). il sistema si passa al kernel per uuid, unico per ogni disco: con la chiavetta attaccata a un disco
# installato le etichette sono doppie. senza uuid in grubenv (dischi vecchi) restano le etichette.
# con windows sullo stesso disco (windows o windows_efi in grubenv) c'e' un menu di cinque secondi
cat > "$LAVORO/grub.cfg" <<'EOF'
set timeout=0
insmod part_msdos
insmod part_gpt
insmod fat
set dav=$root
set ambiente=($dav)/grub/grubenv
load_env -f $ambiente
if [ -z "$attivo" ]; then set attivo=A; fi
if [ "$prova" = "1" ]; then
	if [ "$tentativi" = "3" ]; then set tentativi=2
	elif [ "$tentativi" = "2" ]; then set tentativi=1
	elif [ "$tentativi" = "1" ]; then set tentativi=0
	else
		set attivo=$precedente
		set prova=0
		set tornato=1
	fi
	save_env -f $ambiente attivo prova tentativi tornato
fi
if [ "$attivo" = "B" ]; then set sis=$uuidB; else set sis=$uuidA; fi
if [ -n "$sis" ]; then
	set radice="root=UUID=$sis resurgo.avvio=UUID=$avvio resurgo.dati=UUID=$dati"
else
	set radice="root=LABEL=sistema$attivo"
fi
if [ -n "$windows" ]; then set timeout=5; fi
if [ -n "$windows_efi" ]; then set timeout=5; fi
export dav attivo radice windows windows_efi
menuentry "Resurgo" {
	linux ($dav)/$attivo/vmlinuz $radice rootfstype=erofs ro modules=erofs resurgo.slot=$attivo panic=10 RIGA_SERIALE quiet psi=1
	initrd ($dav)/$attivo/initramfs
}
if [ -n "$windows" ]; then
	menuentry "Windows" {
		insmod ntfs
		insmod chain
		search --no-floppy --fs-uuid --set=root $windows
		chainloader +1
	}
fi
if [ -n "$windows_efi" ]; then
	menuentry "Windows" {
		insmod chain
		search --no-floppy --fs-uuid --set=root $windows_efi
		chainloader /EFI/Microsoft/Boot/bootmgfw.efi
	}
fi
EOF
sed -i -e "s|RIGA_SERIALE|console=$SERIALE,115200 console=tty1|" "$LAVORO/grub.cfg"
install -Dm644 "$LAVORO/grub.cfg" "$R/usr/share/resurgo/grub.cfg"

# utente con accesso automatico su tty1, console seriale per il debug
echo "$UTENTE:x:1000:1000:Resurgo:/home/$UTENTE:/bin/sh" >> "$R/etc/passwd"
echo "$UTENTE:x:1000:" >> "$R/etc/group"
echo "$UTENTE:!::0:::::" >> "$R/etc/shadow"
awk -F: -v OFS=: -v u="$UTENTE" '$1 ~ /^(video|input|audio|seat|netdev)$/ { $4 = ($4 == "" ? u : $4 "," u) } 1' \
	"$R/etc/group" > "$LAVORO/group" && cat "$LAVORO/group" > "$R/etc/group"
sed -i 's|^tty1::.*|tty1::respawn:/bin/login -f '"$UTENTE"'|' "$R/etc/inittab"
grep -q "^$SERIALE" "$R/etc/inittab" || echo "$SERIALE::respawn:/sbin/getty -L 115200 $SERIALE vt100" >> "$R/etc/inittab"

mkdir -p "$R/home/$UTENTE"
cp -r "$QUI/home/." "$R/home/$UTENTE/"
# le cartelle di sempre, in italiano, e dove le cercano i programmi
for d in Documenti Immagini Musica Scaricati Video; do mkdir -p "$R/home/$UTENTE/$d"; done
mkdir -p "$R/home/$UTENTE/.config"
printf 'XDG_DOCUMENTS_DIR="$HOME/Documenti"\nXDG_PICTURES_DIR="$HOME/Immagini"\nXDG_MUSIC_DIR="$HOME/Musica"\nXDG_DOWNLOAD_DIR="$HOME/Scaricati"\nXDG_VIDEOS_DIR="$HOME/Video"\nXDG_DESKTOP_DIR="$HOME"\n' > "$R/home/$UTENTE/.config/user-dirs.dirs"
if [ -n "$PROVA" ]; then
	echo "/dev/$SERIALE" > "$R/etc/resurgo-seriale"
	# niente login sulla seriale: getty si riprenderebbe il dispositivo e le misure non arriverebbero
	sed -i "/^$SERIALE::/d" "$R/etc/inittab"
	install -m755 "$QUI/prova/seriale.start" "$R/etc/local.d/seriale.start"
	if [ -f "$QUI/prova/$PROVA.start" ]; then install -m755 "$QUI/prova/$PROVA.start" "$R/etc/local.d/$PROVA.start"; fi
	# PROVA=integrita: le impronte di librerie e programmi, per ricontrollarle sulla macchina
	if [ "$PROVA" = integrita ]; then
		(cd "$R" && find usr/lib usr/bin usr/libexec lib -type f -size +0 | sort | xargs md5sum) > "$LAVORO/impronte"
		install -Dm644 "$LAVORO/impronte" "$R/usr/share/resurgo/impronte"
	fi
	# PROVA=installa: il motore finto dell'installatore (che non tocca i dischi) e i dischi finti di motore.start
	if [ "$PROVA" = installa ]; then
		install -m755 "$QUI/prova/motore-finto" "$R/usr/local/bin/motore-finto"
		install -m755 "$QUI/prova/motore.start" "$R/etc/local.d/motore.start"
	fi
	if [ -f "$QUI/prova/$PROVA.pacchetti" ]; then apk --root "$R" --arch "$ARCH" add --no-cache -q $(cat "$QUI/prova/$PROVA.pacchetti"); fi
	if [ -f "$QUI/prova/misura-$PROVA" ]; then
		install -m755 "$QUI/prova/misura-$PROVA" "$R/usr/local/bin/misura"
		# l'autostart della casa sostituisce quello di sistema: lo copio e ci aggiungo la misura
		mkdir -p "$R/home/$UTENTE/.config/labwc"
		cp "$R/etc/xdg/labwc/autostart" "$R/home/$UTENTE/.config/labwc/autostart"
		echo "misura &" >> "$R/home/$UTENTE/.config/labwc/autostart"
	fi
	if [ -d "$R/usr/share/favilla" ]; then install -m644 "$QUI/prova/prova-js.html" "$R/usr/share/favilla/prova-js.html"; fi
	servizio default local
	echo "${ATTESA_DESKTOP:-60}" > "$R/etc/resurgo-attesa-desktop"
	# PROVA_AMBIENTE="NOME=valore": una variabile in piu' per il desktop (per esempio WLR_NO_HARDWARE_CURSORS=1)
	if [ -n "${PROVA_AMBIENTE:-}" ]; then sed -i "1i export $PROVA_AMBIENTE" "$R/home/$UTENTE/.profile"; fi
fi
# versione guasta per le prove: senza compositore il desktop non arriva mai
if [ "${ROTTA:-0}" = 1 ]; then rm -f "$R/usr/bin/labwc"; fi
chown -R 1000:1000 "$R/home/$UTENTE"

# l'initramfs rifatto alla fine, con i moduli rimasti e l'init di alpine con il pezzo nostro
# (initramfs-vivo): letto prima di cercare la radice, e la sua resurgo_vivo_dopo prima di switch_root
K=$(ls "$R/lib/modules")
sed -e '/^# zpool reports/i [ -f /usr/share/resurgo/initramfs-vivo ] \&\& . /usr/share/resurgo/initramfs-vivo' \
	-e '/exec switch_root/i [ -n "$RESURGO_VIVO" ] \&\& resurgo_vivo_dopo' \
	"$R/usr/share/mkinitfs/initramfs-init" > "$LAVORO/init"
[ "$(grep -c resurgo "$LAVORO/init")" = 3 ] || { echo "init di alpine cambiato: initramfs-vivo non agganciato" >&2; exit 1; }
mkinitfs -q -b "$R" -c "$R/etc/mkinitfs/mkinitfs.conf" -P "$R/etc/mkinitfs/features.d" -i "$LAVORO/init" \
	-o "$R/boot/initramfs-$KERNEL" "$K"
# leggibili da tutti: dalla rete li manda dnsmasq, che non gira come root
chmod 644 "$R/boot/initramfs-$KERNEL" "$R/boot/vmlinuz-$KERNEL"

# /etc/shadow in /var, dove si scrive (la password che sblocca lo schermo): /etc resta in sola lettura e
# /etc/shadow e' un collegamento. leggibile dal gruppo shadow, come prima: swaylock e' setgid shadow
mkdir -p "$R/var/lib/resurgo"
mv "$R/etc/shadow" "$R/var/lib/resurgo/shadow"
chown 0:"$(awk -F: '$1 == "shadow" { print $3 }' "$R/etc/group")" "$R/var/lib/resurgo/shadow"
chmod 640 "$R/var/lib/resurgo/shadow"
ln -s /var/lib/resurgo/shadow "$R/etc/shadow"
# copia di partenza: chi aggiorna con a/b tiene il suo /var, che non l'ha. resurgo-avvio la mette se manca
cp -p "$R/var/lib/resurgo/shadow" "$R/usr/share/resurgo/shadow"

# radice in sola lettura: /var e le case stanno nella partizione dati, /tmp in memoria
mkdir -p "$LAVORO/dati"
mv "$R/home" "$LAVORO/dati/home"
cp -a "$R/var/." "$LAVORO/dati/"
rm -rf "$R/var" && mkdir -p "$R/var" "$R/avvio"
ln -s var/home "$R/home"
cat > "$R/etc/fstab" <<EOF
/dev/root	/	erofs	ro	0 0
/dev/resurgo/dati	/var	ext4	rw,noatime	0 2
/dev/resurgo/avvio	/avvio	vfat	rw,noatime,umask=0077	0 2
tmpfs	/tmp	tmpfs	nosuid,nodev,mode=1777	0 0
EOF
# quando resurgo parte da un file o dalla rete /var e' in memoria, e parte da questa copia (initramfs-vivo)
tar -C "$LAVORO/dati" -cf "$R/usr/share/resurgo/var-iniziale.tar" .

# --- l'aggiornamento: il sistema in erofs, compresso e firmato.
# erofs e' fatto per i sistemi in sola lettura: compresso con lz4 occupa circa la meta' e si legge veloce
# anche su un processore vecchio. l'etichetta e' provvisoria ("sistema"): resurgo-aggiorna la cambia in
# sistemaA o sistemaB scrivendo nel superblocco, che per questo non ha la somma di controllo (nosbcrc)
# EROFS_Z=no lo fa senza compressione (per le prove)
EROFS_Z=${EROFS_Z:--zlz4hc,12 -C65536 -Eztailpacking,nosbcrc}
[ "$EROFS_Z" = no ] && EROFS_Z=-Enosbcrc
mkfs.erofs $EROFS_Z -L sistema "$LAVORO/sistema.img" "$R" >/dev/null
if [ $(( $(od -An -tu4 -j1032 -N4 "$LAVORO/sistema.img" | tr -d ' ') & 1 )) != 0 ]; then
	echo "erofs con la somma di controllo del superblocco: serve nosbcrc per cambiare l'etichetta" >&2; exit 1
fi
MB_SISTEMA=$(( ($(stat -c %s "$LAVORO/sistema.img") + 1048575) / 1048576 ))
# riscv64 ha il kernel lts con tutti i moduli e mesa con llvm: serve una partizione piu' grande
SLOT_MB=${SLOT_MB:-$([ "$ARCH" = riscv64 ] && echo 2048 || echo 1024)}
if [ "$MB_SISTEMA" -gt "$SLOT_MB" ]; then echo "il sistema ($MB_SISTEMA MB) non sta nella partizione ($SLOT_MB MB)" >&2; exit 1; fi
AGG="$OUT/aggiornamento-$ARCH-$RESURGO_VERSIONE"
rm -rf "$AGG" && mkdir -p "$AGG"
zstd -q -19 -T0 "$LAVORO/sistema.img" -o "$AGG/sistema.img.zst"
{
	echo "versione=$RESURGO_VERSIONE"
	echo "arch=$ARCH"
	echo "byte=$(stat -c %s "$LAVORO/sistema.img")"
	echo "sha256=$(sha256sum "$LAVORO/sistema.img" | cut -d' ' -f1)"
	# quanto si scarica: per lo spazio e l'avanzamento di resurgo-scarica-aggiornamento
	echo "compresso=$(stat -c %s "$AGG/sistema.img.zst")"
} > "$AGG/manifesto"
openssl dgst -sha256 -sign /chiavi/resurgo.rsa -out "$AGG/manifesto.firma" "$AGG/manifesto"

# --- il disco completo
# AVVIO tiene anche kernel e initramfs dei due sistemi (in /A e /B): grub non sa leggere erofs compresso
MB_AVVIO=128
DATI_MB=$(( $(du -sm "$LAVORO/dati" | cut -f1) + 256 + ${SPAZIO_MB:-$([ -n "$PROVA" ] && echo 512 || echo 0)} ))
# gli identificativi di questo disco, che grub passa al kernel (vedi grub.cfg): le partizioni dei sistemi
# (per resurgo-aggiorna), il sistema A, AVVIO e i dati
nuovo_uuid() { cat /proc/sys/kernel/random/uuid; }
UUID_DATI=$(nuovo_uuid); UUID_A=$(nuovo_uuid)
VOLID=$(od -An -N4 -tx4 /dev/urandom | tr -d ' \n'); FATUUID=$(echo "$VOLID" | tr a-f A-F | sed 's/^\(....\)/\1-/')
mkfs.ext4 -q -L dati -U "$UUID_DATI" -d "$LAVORO/dati" "$LAVORO/dati.img" "${DATI_MB}M"

grub-editenv "$LAVORO/grubenv" create
if [ "$AVVIO" = bios ]; then
	ID=$(od -An -N4 -tx4 /dev/urandom | tr -d ' \n'); PARTE_A=$ID-02; PARTE_B=$ID-03
else
	PARTE_A=$(nuovo_uuid); PARTE_B=$(nuovo_uuid)
fi
grub-editenv "$LAVORO/grubenv" set attivo=A prova=0 parteA="$PARTE_A" parteB="$PARTE_B" uuidA="$UUID_A" avvio="$FATUUID" dati="$UUID_DATI"

mkfs.vfat -n AVVIO -i "$VOLID" -C "$LAVORO/avvio.img" $((MB_AVVIO * 1024)) >/dev/null
mmd -i "$LAVORO/avvio.img" ::/grub ::/A ::/B
mcopy -i "$LAVORO/avvio.img" "$LAVORO/grub.cfg" "$LAVORO/grubenv" ::/grub/
mcopy -i "$LAVORO/avvio.img" "$R/boot/vmlinuz-$KERNEL" ::/A/vmlinuz
mcopy -i "$LAVORO/avvio.img" "$R/boot/initramfs-$KERNEL" ::/A/initramfs

# sistema A: la stessa immagine dell'aggiornamento, con l'etichetta giusta (nel superblocco, a 1024+64)
cp "$LAVORO/sistema.img" "$LAVORO/sistemaA.img"
printf sistemaA | dd of="$LAVORO/sistemaA.img" bs=1 seek=1088 conv=notrunc status=none
# e l'uuid (a 1024+48) che grub passa al kernel
for h in $(echo "$UUID_A" | tr -d '-' | sed 's/../& /g'); do printf "\\$(printf %03o "0x$h")"; done |
	dd of="$LAVORO/sistemaA.img" bs=1 seek=1072 conv=notrunc status=none

IMG="$OUT/resurgo-$ARCH${PROVA:+-$PROVA}${NOME:+-$NOME}.img"
P2=$((1 + MB_AVVIO)); P3=$((P2 + SLOT_MB)); P4=$((P3 + SLOT_MB))
truncate -s $((P4 + DATI_MB + 1))M "$IMG"
if [ "$AVVIO" = bios ]; then
	printf 'label: dos\nlabel-id: 0x%s\nstart=1MiB, size=%sMiB, type=c, bootable\nstart=%sMiB, size=%sMiB, type=83\nstart=%sMiB, size=%sMiB, type=83\nstart=%sMiB, size=%sMiB, type=83\n' \
		$ID $MB_AVVIO $P2 $SLOT_MB $P3 $SLOT_MB $P4 $DATI_MB | sfdisk -q "$IMG"
else
	printf 'label: gpt\nstart=1MiB, size=%sMiB, type=U\nstart=%sMiB, size=%sMiB, type=L, uuid=%s\nstart=%sMiB, size=%sMiB, type=L, uuid=%s\nstart=%sMiB, size=%sMiB, type=L\n' \
		$MB_AVVIO $P2 $SLOT_MB $PARTE_A $P3 $SLOT_MB $PARTE_B $P4 $DATI_MB | sfdisk -q "$IMG"
fi
dd if="$LAVORO/sistemaA.img" of="$IMG" bs=1M seek=$P2 conv=notrunc status=none
dd if="$LAVORO/dati.img" of="$IMG" bs=1M seek=$P4 conv=notrunc status=none

# grub: sul pc nel buco dopo l'mbr (grub-bios-setup lavora sul file, senza montare niente),
# su arm come applicazione efi nella partizione di avvio. tutti e due leggono /grub/grub.cfg da AVVIO
if [ "$AVVIO" = bios ]; then
	MODULI="biosdisk part_msdos part_gpt fat search search_label search_fs_file search_fs_uuid configfile loadenv normal linux echo test"
	mkdir -p "$LAVORO/grub-i386"
	cp /usr/lib/grub/i386-pc/* "$LAVORO/grub-i386/"
	printf 'search --no-floppy --fs-uuid --set=root %s\nset prefix=($root)/grub\nconfigfile ($root)/grub/grub.cfg\n' "$FATUUID" > "$LAVORO/primo.cfg"
	grub-mkimage -O i386-pc -d "$LAVORO/grub-i386" -o "$LAVORO/grub-i386/core.img" -c "$LAVORO/primo.cfg" -p /grub $MODULI
	dd if="$LAVORO/avvio.img" of="$IMG" bs=1M seek=1 conv=notrunc status=none
	# quello che fa grub-bios-setup, a mano (lui vuole un disco vero, qui c'e' un file):
	# core.img dal settore 1, nel buco prima della prima partizione; boot.img nei primi 440 byte dell'mbr,
	# cosi' la tabella delle partizioni resta. boot.img punta gia' al settore 1 e core.img al 2:
	# resta da scrivere quanti settori seguono, nei due byte a 508 del primo settore di core.img
	SETTORI=$(( ($(stat -c %s "$LAVORO/grub-i386/core.img") + 511) / 512 ))
	[ "$SETTORI" -lt 2000 ] || { echo "core.img troppo grande: $SETTORI settori" >&2; exit 1; }
	dd if="$LAVORO/grub-i386/core.img" of="$IMG" bs=512 seek=1 conv=notrunc status=none
	RESTO=$((SETTORI - 1))
	printf "$(printf '\\%03o\\%03o' $((RESTO % 256)) $((RESTO / 256)))" | dd of="$IMG" bs=1 seek=$((512 + 508)) conv=notrunc status=none
	dd if="$LAVORO/grub-i386/boot.img" of="$IMG" bs=440 count=1 conv=notrunc status=none
fi
if [ -n "${GRUB_EFI:-}" ]; then
	# la partizione AVVIO e' fat32 normale (tipo c, non ef): i firmware uefi la leggono lo stesso, come per
	# le chiavette fatte con rufus, e windows le da' una lettera, cosi' il rapporto sull'hardware si apre
	# standalone: i moduli per gpt e fat vanno caricati prima di cercare la partizione, e prefix resta quello
	# interno (memdisk), dove stanno tutti i moduli
	printf 'insmod part_gpt\ninsmod part_msdos\ninsmod fat\nsearch --no-floppy --fs-uuid --set=root %s\nconfigfile ($root)/grub/grub.cfg\n' "$FATUUID" > "$LAVORO/primo.cfg"
	grub-mkstandalone -O $GRUB_EFI -o "$LAVORO/$FILE_EFI" "boot/grub/grub.cfg=$LAVORO/primo.cfg"
	mmd -i "$LAVORO/avvio.img" ::/EFI ::/EFI/BOOT
	mcopy -i "$LAVORO/avvio.img" "$LAVORO/$FILE_EFI" ::/EFI/BOOT/
	dd if="$LAVORO/avvio.img" of="$IMG" bs=1M seek=1 conv=notrunc status=none
fi

sha256sum "$IMG" | sed "s|$OUT/||" > "$IMG.sha256"
echo "$ARCH v$RESURGO_VERSIONE: disco $(du -m "$IMG" | cut -f1) MB (sistema $MB_SISTEMA MB in partizioni da $SLOT_MB), aggiornamento $(du -m "$AGG/sistema.img.zst" | cut -f1) MB"
