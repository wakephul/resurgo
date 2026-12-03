#!/bin/sh
# dopo costruisci.sh: prepara i file da caricare sui rilasci di github per gli aggiornamenti da internet
# (resurgo-scarica-aggiornamento). non pubblica niente: scrive i comandi da dare.
#   build/prepara-rilascio.sh out/aggiornamento-aarch64-2 [chiave pubblica]
# esce con
#   out/rilascio/aggiornamento-<arch>-<versione>/   sistema.img.zst, manifesto, manifesto.firma
#   out/rilascio/aggiornamenti/                     manifesto-<arch> e .firma: l'indice, sempre lo stesso rilascio
set -eu

AGG=${1:?"uso: prepara-rilascio.sh out/aggiornamento-<arch>-<versione> [chiave.pub]"}
CHIAVE=${2:-$HOME/.resurgo-chiavi/resurgo.rsa.pub}
QUI=$(cd "$(dirname "$0")" && pwd)
RIL=${RILASCIO:-$QUI/../out/rilascio}

for f in sistema.img.zst manifesto manifesto.firma; do [ -f "$AGG/$f" ] || { echo "manca $AGG/$f" >&2; exit 1; }; done
# la stessa prova che fara' il computer: un indice con la firma sbagliata non deve arrivare a nessuno
openssl dgst -sha256 -verify "$CHIAVE" -signature "$AGG/manifesto.firma" "$AGG/manifesto" >/dev/null \
	|| { echo "firma non valida con $CHIAVE" >&2; exit 1; }
valore() { sed -n "s/^$1=//p" "$AGG/manifesto"; }
ARCH=$(valore arch); V=$(valore versione); C=$(valore compresso)
[ -n "$ARCH" ] && [ -n "$V" ] || { echo "manifesto senza arch o versione" >&2; exit 1; }
# senza "compresso" (costruito prima) va lo stesso, ma senza avanzamento e con un controllo dello spazio largo
if [ -z "$C" ]; then echo "attenzione: manifesto senza compresso=, ricostruire se possibile" >&2
elif [ "$C" != "$(wc -c < "$AGG/sistema.img.zst" | tr -d ' ')" ]; then echo "compresso= diverso da sistema.img.zst" >&2; exit 1; fi

NOME=aggiornamento-$ARCH-$V
rm -rf "$RIL/$NOME"; mkdir -p "$RIL/$NOME" "$RIL/aggiornamenti"
cp "$AGG/sistema.img.zst" "$AGG/manifesto" "$AGG/manifesto.firma" "$RIL/$NOME/"
cp "$AGG/manifesto" "$RIL/aggiornamenti/manifesto-$ARCH"
cp "$AGG/manifesto.firma" "$RIL/aggiornamenti/manifesto-$ARCH.firma"

# ponytail: --clobber cambia i due file dell'indice uno dopo l'altro: chi controlla proprio in quel momento
# trova la firma sbagliata, scarta l'indice e riprova l'ora dopo
cat <<FINE
pronti in $RIL. per pubblicare (prima il sistema, poi l'indice: l'indice non deve mai indicare file che non ci sono):
  gh release create $NOME --repo wakephul/resurgo --title "Resurgo $V ($ARCH)" --notes "aggiornamento $V per $ARCH" $RIL/$NOME/*
  gh release view aggiornamenti --repo wakephul/resurgo >/dev/null 2>&1 || gh release create aggiornamenti --repo wakephul/resurgo --title "Indice degli aggiornamenti" --notes "l'ultima versione per ogni architettura, firmata" --latest=false
  gh release upload aggiornamenti --repo wakephul/resurgo --clobber $RIL/aggiornamenti/manifesto-$ARCH $RIL/aggiornamenti/manifesto-$ARCH.firma
FINE
