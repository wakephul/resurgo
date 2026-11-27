#!/bin/sh
# prova automatica nell'app per mac: avvia l'immagine di prova, legge la seriale, fa le foto della finestra
# quando la prova le chiede ("MISURA scatta nome") e chiude tutto quando la prova dice "MISURA fine".
# l'immagine si fa con PROVA=mac SERIALE_PROVA=hvc0 build/costruisci.sh aarch64 (in un container arm64).
# le misure finiscono in out/mac/misure.txt, le foto in out/mac/foto/. RESTA=secondi lascia acceso dopo la
# fine (per vedere se succede qualcosa a macchina ferma: la seriale intera e' in out/mac/disco-prova.img.seriale)
set -eu
QUI=$(cd "$(dirname "$0")" && pwd)
M=$(cd "$QUI/.." && pwd)/out/mac
export IMMAGINE=${IMMAGINE:-$M/../resurgo-aarch64-mac.img} DISCO=${DISCO:-$M/disco-prova.img}
FOTO=${FOTO:-$M/foto}
mkdir -p "$FOTO"
rm -f "$DISCO.seriale"
"$QUI/prova-sul-mac.sh" da-capo &
APP=$!
# l'id della finestra, per screencapture
cat > "$M/finestra.swift" <<'FINE'
import CoreGraphics
let l = CGWindowListCopyWindowInfo(.optionOnScreenOnly, kCGNullWindowID) as! [[String: Any]]
for w in l where (w["kCGWindowOwnerName"] as? String) == "Resurgo" && (w["kCGWindowName"] as? String) == "Resurgo" {
	print(w["kCGWindowNumber"]!); break
}
FINE
until [ -f "$DISCO.seriale" ]; do sleep 1; done
MISURE=${MISURE:-$M/misure.txt}
: > "$MISURE"
CR=$(printf '\r')
tail -n +1 -F "$DISCO.seriale" 2>/dev/null | while IFS= read -r riga; do
	riga=${riga%"$CR"}
	case "$riga" in
	"MISURA scatta "*)
		nome=${riga#MISURA scatta }
		screencapture -x -o -l "$(swift "$M/finestra.swift")" "$FOTO/$nome.png" && echo "foto $nome" ;;
	"MISURA fine"*) echo fine >> "$MISURE"; sleep "${RESTA:-0}"; pkill -f "resurgo-vm $DISCO" || true
		# senza questo tail resterebbe ad aspettare righe che non arrivano piu'
		pkill -f "tail -n \+1 -F $DISCO.seriale" || true; break ;;
	"MISURA "*) echo "${riga#MISURA }" | tee -a "$MISURE" ;;
	esac
done
wait "$APP" 2>/dev/null || true
