#!/bin/sh
# rifa' i modelli delle traduzioni (resurgo.pot, favilla.pot) dal codice e li fonde nei .po di ogni lingua.
# si lancia dopo aver cambiato un testo, poi si traducono le righe nuove (msgstr vuoto) o cambiate (fuzzy):
#   docker run --rm -v "$PWD":/resurgo alpine:3.24 /resurgo/build/lingue.sh
# dominio "resurgo" (shell/po): le finestre (shell/*.c), gli script del sistema (build/sistema, via resurgo-testo),
# i nomi e le descrizioni del catalogo dei programmi, i .desktop di shell/applicazioni (msgfmt --desktop).
# dominio "favilla" (favilla/po): il browser, compresi i testi di nuova.html (favilla li sostituisce).
set -eu
cd "$(dirname "$0")/.."
command -v xgettext >/dev/null || apk add -q gettext >/dev/null
T=$(mktemp -d)

# il catalogo: nome (campo 2) e descrizione (campo 3) di ogni programma, come stringhe C per xgettext
grep -v '^#' build/sistema/programmi-catalogo | awk -F'|' 'NF > 3 {
	gsub(/"/, "\\\"", $2); gsub(/"/, "\\\"", $3)
	printf "/* catalogo: %s */\n_(\"%s\");\n_(\"%s\");\n", $1, $2, $3 }' > "$T/catalogo.c"

xgettext --from-code=UTF-8 -L C -k_ -kN_ -kC_:1c,2 --add-comments=traduttori: --package-name=resurgo \
	-o "$T/c.pot" shell/*.c shell/*.h
(cd "$T" && xgettext --from-code=UTF-8 -L C -k_ -o catalogo.pot catalogo.c)
# negli script la frase e' il primo argomento di queste funzioni (fermo: il secondo). solo quelli che parlano
# alla persona: resurgo-aggiorna scrive solo nel registro
# (xgettext non vede un comando subito dopo then, else o do: nelle copie per lui ci va un punto e virgola)
for f in resurgo-programmi resurgo-installa-disco resurgo-scarica-aggiornamento resurgo-stampanti resurgo-condividi \
	resurgo-avvio.initd; do
	mkdir -p "$T/build/sistema"
	sed -E 's/(^|[[:space:];])(then|else|do) /\1\2; /g' "build/sistema/$f" > "$T/build/sistema/$f"
done
(cd "$T" && xgettext --from-code=UTF-8 -L Shell -kt -kresurgo-testo -kerrore -ksenza_rete -kpasso -kfinale -kno \
	-kfallisce -kpasso_piano -kfermo:2 -kstato -o sh.pot build/sistema/*)
xgettext --from-code=UTF-8 -L Desktop -o "$T/desktop.pot" shell/applicazioni/*.desktop
msgcat --use-first -o shell/po/resurgo.pot "$T/c.pot" "$T/catalogo.pot" "$T/sh.pot" "$T/desktop.pot"

xgettext --from-code=UTF-8 -L C -k_ -kN_ --add-comments=traduttori: --package-name=favilla \
	-o favilla/po/favilla.pot favilla/favilla.c

for d in shell/po:resurgo favilla/po:favilla; do
	cartella=${d%:*} dominio=${d#*:}
	for l in $(cat "$cartella/LINGUAS"); do
		if [ -f "$cartella/$l.po" ]; then
			msgmerge --quiet --update --backup=none --no-fuzzy-matching "$cartella/$l.po" "$cartella/$dominio.pot"
		else
			msginit -i "$cartella/$dominio.pot" -o "$cartella/$l.po" -l "$l" --no-translator
		fi
		# quante mancano: si traducono prima di compilare il pacchetto
		echo "$cartella/$l.po: $(msgattrib --untranslated "$cartella/$l.po" | grep -c '^msgid ' || true) senza traduzione"
		# il codice attacca le frasi una all'altra: gli spazi in testa e in coda devono restare come nell'italiano
		awk 'function prova() { if (id != "" && s != "" && ((id ~ /^ /) != (s ~ /^ /) || (id ~ / $/) != (s ~ / $/)))
				print FILENAME ": spazi diversi in \"" id "\"" }
			/^msgid / { prova(); id = ""; s = ""; c = "id" } /^msgstr / { c = "s" } /^(msgctxt|msgid_plural|msgstr\[)/ { c = "" }
			/^(msgid |msgstr |")/ { t = $0; sub(/^[^"]*"/, "", t); sub(/"$/, "", t); if (c == "id") id = id t; else if (c == "s") s = s t }
			END { prova() }' "$cartella/$l.po"
	done
done
rm -rf "$T"
