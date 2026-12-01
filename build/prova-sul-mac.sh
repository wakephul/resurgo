#!/bin/sh
# prova resurgo in una finestra su un mac con apple silicon, senza installare niente: compila
# build/mac/resurgo-vm.swift (serve swiftc, che c'e' con xcode o con gli strumenti da riga di comando)
# in out/mac/Resurgo.app e gli fa avviare una copia del disco aarch64. x86 e x86_64 su questi mac non si
# virtualizzano.
#   build/prova-sul-mac.sh           riparte dal disco dell'ultima volta (out/mac/disco.img)
#   build/prova-sul-mac.sh da-capo   rifa il disco dall'immagine costruita
#   build/prova-sul-mac.sh installa  l'installazione da capo: parte dalla chiavetta (una copia dell'immagine)
#                                    con accanto un disco vuoto da 16 GB, come un pc da installare
#   build/prova-sul-mac.sh installato  riparte dal disco installato, senza chiavetta
# variabili: IMMAGINE (default out/resurgo-aarch64.img), MEMORIA_MB (default 1024; 512 come un pc vecchio),
#            DISCO (default out/mac/disco.img), PROCESSORI (default 2)
set -eu

QUI=$(cd "$(dirname "$0")" && pwd)
OUT=$(cd "$QUI/.." && pwd)/out
M=$OUT/mac
APP=$M/Resurgo.app
IMMAGINE=${IMMAGINE:-$OUT/resurgo-aarch64.img}
DISCO=${DISCO:-$M/disco.img}
mkdir -p "$M"

if [ "$(uname -m)" != arm64 ]; then echo "serve un mac con apple silicon" >&2; exit 1; fi

# un'app vera (con Info.plist e icona) e non solo un eseguibile: cosi' sta nel dock e macOS la tratta come
# le altre finestre
if [ ! -x "$APP/Contents/MacOS/resurgo-vm" ] || [ "$QUI/mac/resurgo-vm.swift" -nt "$APP/Contents/MacOS/resurgo-vm" ]; then
	rm -rf "$APP"
	mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources"
	swiftc -O -o "$APP/Contents/MacOS/resurgo-vm" "$QUI/mac/resurgo-vm.swift"
	sips -s format icns "$QUI/../brand/logo/resurgo-icona-512.png" --out "$APP/Contents/Resources/resurgo.icns" >/dev/null
	cat > "$APP/Contents/Info.plist" <<-FINE
	<?xml version="1.0" encoding="UTF-8"?>
	<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
	<plist version="1.0"><dict>
	<key>CFBundleIdentifier</key><string>resurgo.prova-sul-mac</string>
	<key>CFBundleName</key><string>Resurgo</string>
	<key>CFBundleExecutable</key><string>resurgo-vm</string>
	<key>CFBundleIconFile</key><string>resurgo</string>
	<key>CFBundlePackageType</key><string>APPL</string>
	<key>LSMinimumSystemVersion</key><string>13.0</string>
	</dict></plist>
	FINE
	# senza questo permesso macOS non lascia usare Virtualization.framework
	cat > "$M/permessi.plist" <<-FINE
	<?xml version="1.0" encoding="UTF-8"?>
	<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
	<plist version="1.0"><dict><key>com.apple.security.virtualization</key><true/></dict></plist>
	FINE
	codesign -s - -f --entitlements "$M/permessi.plist" "$APP" 2>/dev/null
fi

if [ ! -f "$IMMAGINE" ]; then
	echo "manca $IMMAGINE: va costruita prima (vedi build/costruisci.sh)" >&2
	exit 1
fi
# su apfs cp -c fa una copia istantanea che non occupa spazio finche' non cambia. dd con seek allunga il
# file senza scriverci: resta vuoto (sparso) finche' non ci si scrive
case ${1:-} in
installa)
	rm -f "$M/chiavetta.img" "$M/installato.img" "$M/installato.img.efi"
	cp -c "$IMMAGINE" "$M/chiavetta.img" 2>/dev/null || cp "$IMMAGINE" "$M/chiavetta.img"
	dd if=/dev/null of="$M/chiavetta.img" bs=1m seek=8192 2>/dev/null
	dd if=/dev/null of="$M/installato.img" bs=1m seek=16384 2>/dev/null
	echo "parte dalla chiavetta: installa Resurgo sul disco da 16 GB, poi spegni e usa: build/prova-sul-mac.sh installato"
	exec "$APP/Contents/MacOS/resurgo-vm" "$M/installato.img" "${MEMORIA_MB:-2048}" "${PROCESSORI:-2}" "$M/chiavetta.img" ;;
installato)
	[ -f "$M/installato.img" ] || { echo "prima: build/prova-sul-mac.sh installa" >&2; exit 1; }
	exec "$APP/Contents/MacOS/resurgo-vm" "$M/installato.img" "${MEMORIA_MB:-2048}" "${PROCESSORI:-2}" ;;
esac

if [ "${1:-}" = da-capo ] || [ ! -f "$DISCO" ]; then
	rm -f "$DISCO" "$DISCO.efi"
	cp -c "$IMMAGINE" "$DISCO" 2>/dev/null || cp "$IMMAGINE" "$DISCO"
	# un disco da 8 GB come una chiavetta: al primo avvio resurgo allarga i dati fin li'
	dd if=/dev/null of="$DISCO" bs=1m seek=8192 2>/dev/null
elif [ "$IMMAGINE" -nt "$DISCO" ]; then
	echo "c'e' un'immagine piu' nuova del disco: per usarla, build/prova-sul-mac.sh da-capo"
fi

exec "$APP/Contents/MacOS/resurgo-vm" "$DISCO" "${MEMORIA_MB:-1024}" "${PROCESSORI:-2}"
