#!/bin/sh
# prova di resurgo-scarica-aggiornamento in un container, con una chiave usa e getta e un server locale:
#   docker run --rm --privileged --platform linux/arm64 -v "$PWD":/resurgo:ro alpine:3.24 /resurgo/build/prova/scarica-aggiornamento.sh
# (--privileged per mettere resurgo.slot= in /proc/cmdline e montare un tmpfs piccolo)
set -u
apk add -q openssl zstd busybox-extras grub >/dev/null 2>&1
S=/resurgo/build/sistema
install -m755 $S/resurgo-scarica-aggiornamento /usr/sbin/
install -m755 $S/resurgo-aggiorna /usr/sbin/resurgo-aggiorna-vero
mkdir -p /etc/resurgo /usr/share/resurgo /var/lib/resurgo /avvio/grub /srv/aggiornamenti
echo 1 > /etc/resurgo-versione
echo "BOOT_IMAGE=x root=UUID=y resurgo.slot=A quiet" > /tmp/cmdline && mount --bind /tmp/cmdline /proc/cmdline
echo base=http://127.0.0.1:8080 > /etc/resurgo/aggiornamenti
cd /tmp
openssl genrsa -out finta.key 2048 2>/dev/null; openssl rsa -in finta.key -pubout -out /usr/share/resurgo/chiave-aggiornamenti.pub 2>/dev/null
openssl genrsa -out altra.key 2048 2>/dev/null
# un "sistema" finto: 40 MB, poco comprimibile
head -c 40000000 /dev/urandom > sistema.img
fai() { # versione arch chiave
	d=/srv/aggiornamento-$2-$1; mkdir -p $d
	zstd -q -1 -f sistema.img -o $d/sistema.img.zst
	printf 'versione=%s\narch=%s\nbyte=%s\nsha256=%s\ncompresso=%s\n' $1 $2 $(stat -c %s sistema.img) \
		$(sha256sum sistema.img | cut -d' ' -f1) $(stat -c %s $d/sistema.img.zst) > /srv/aggiornamenti/manifesto-$2
	openssl dgst -sha256 -sign $3 -out /srv/aggiornamenti/manifesto-$2.firma /srv/aggiornamenti/manifesto-$2
}
busybox-extras httpd -p 127.0.0.1:8080 -h /srv -v -f 2>/tmp/httpd.log &
sleep 1
grub-editenv /avvio/grub/grubenv create
F=/usr/sbin/resurgo-scarica-aggiornamento
c=/var/lib/resurgo/scaricati
prova() { echo; echo "== $1"; }
# ultimo-controllo si toglie prima di ogni prova: "toccato" vuol dire che il prossimo giro e' tra un giorno
esito() { echo "uscita $1, stato: $(cat /run/resurgo-aggiornamenti), ultimo-controllo: $([ -f /var/lib/resurgo/ultimo-controllo ] && echo toccato || echo no)"
	rm -f /var/lib/resurgo/ultimo-controllo; ls -la $c/* 2>/dev/null | grep -v '^total\|^d' ; }
# uno stub che prende il posto di resurgo-aggiorna: lui ricontrolla la firma e annota
stub() { cat > /usr/sbin/resurgo-aggiorna <<'X'
#!/bin/sh
openssl dgst -sha256 -verify /usr/share/resurgo/chiave-aggiornamenti.pub -signature "$1/manifesto.firma" "$1/manifesto" || exit 1
echo "$1 $(ls $1 | tr '\n' ' ')" > /tmp/passato
echo "resurgo-aggiorna: aggiornamento pronto"
X
chmod +x /usr/sbin/resurgo-aggiorna; }

prova "1. indice firmato con un'altra chiave: rifiutato, niente scaricato"
fai 2 aarch64 altra.key; $F cerca; esito $?
grep -c sistema.img.zst /tmp/httpd.log

prova "2. versione non piu' nuova"
fai 1 aarch64 finta.key; $F cerca; esito $?

prova "3. indice per un'altra architettura (manifesto-aarch64 che dice x86_64)"
fai 2 x86_64 finta.key; cp /srv/aggiornamenti/manifesto-x86_64 /srv/aggiornamenti/manifesto-aarch64; cp /srv/aggiornamenti/manifesto-x86_64.firma /srv/aggiornamenti/manifesto-aarch64.firma
$F cerca; esito $?

prova "4. file sul server rovinato: scaricato, sha256 diverso, cancellato"
fai 2 aarch64 finta.key; cp /srv/aggiornamento-aarch64-2/sistema.img.zst /tmp/buono.zst
printf 'XXXX' | dd of=/srv/aggiornamento-aarch64-2/sistema.img.zst bs=1 seek=5000000 conv=notrunc 2>/dev/null
stub; rm -f /tmp/passato; $F cerca; esito $?; ls /tmp/passato 2>&1

prova "5. ripresa: meta' file gia' scaricato, il resto con -c, poi passato a resurgo-aggiorna (stub)"
cp /tmp/buono.zst /srv/aggiornamento-aarch64-2/sistema.img.zst
mkdir -p $c/2; cp /srv/aggiornamenti/manifesto-aarch64 $c/2/manifesto
head -c 15000000 /tmp/buono.zst > $c/2/sistema.img.zst.parziale
: > /tmp/httpd.log
$F cerca; esito $?; cat /tmp/passato; grep -i "range\|206" /tmp/httpd.log | head -3

prova "6. aggiornamento gia' pronto (grubenv prova=1, attivo B): non si scarica"
grub-editenv /avvio/grub/grubenv set attivo=B prova=1 versione_prova=2
: > /tmp/httpd.log; $F cerca; esito $?; grep -c GET /tmp/httpd.log
prova "6b. in prova (versione_prova = questa)"
echo 2 > /etc/resurgo-versione; $F cerca; esito $?
echo 1 > /etc/resurgo-versione; grub-editenv /avvio/grub/grubenv set prova=0 attivo=A

prova "7. versione che non partiva"
echo 2 > /var/lib/resurgo/fallite; $F cerca; esito $?; rm /var/lib/resurgo/fallite

prova "8. poco spazio (tmpfs da 20 MB)"
rm -rf $c; mkdir -p $c; mount -t tmpfs -o size=20m tmpfs $c; $F cerca; esito $?; umount $c

prova "9. il resurgo-aggiorna vero: firma, arch e versione passano, si ferma alla partizione (nel container non c'e')"
cp /usr/sbin/resurgo-aggiorna-vero /usr/sbin/resurgo-aggiorna
$F cerca; esito $?

prova "10. completato ma non rinominato (wget -c su file intero)"
rm -rf $c/*; mkdir -p $c/2; cp /srv/aggiornamenti/manifesto-aarch64 $c/2/manifesto; cp /tmp/buono.zst $c/2/sistema.img.zst.parziale
stub; rm -f /tmp/passato; $F cerca; esito $?; cat /tmp/passato

prova "11. server spento"
kill %1; $F cerca; esito $?

prova "12. due insieme: il secondo esce subito"
( exec 9>/run/resurgo-aggiornamenti.blocco; flock 9; sleep 3 ) & sleep 1; time $F cerca; echo uscita $?
