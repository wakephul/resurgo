# /etc/profile.d/resurgo.sh: la sessione di tty1 (il desktop). sta nel sistema e non in ~/.profile, che resta
# quello del primo avvio: cosi' arriva anche ai computer gia' installati, con gli aggiornamenti
# la lingua scelta (benvenuto, impostazioni, installatore: vedi shell/lingua.h), se no quella del sistema:
# i programmi (gtk, pcmanfm, webkit, i nostri) e la tastiera. vale da questo accesso in poi
# ponytail: la tastiera segue la lingua; una scelta a parte (svizzera, belga, inglese uk) quando servira'
L=$(cat "$HOME/.config/resurgo/lingua" 2>/dev/null || cat /etc/resurgo/lingua 2>/dev/null)
case $L in
	en) export LANG=en_US.UTF-8 XKB_DEFAULT_LAYOUT=us ;;
	fr) export LANG=fr_FR.UTF-8 XKB_DEFAULT_LAYOUT=fr ;;
	es) export LANG=es_ES.UTF-8 XKB_DEFAULT_LAYOUT=es ;;
	de) export LANG=de_DE.UTF-8 XKB_DEFAULT_LAYOUT=de ;;
	pt) export LANG=pt_PT.UTF-8 XKB_DEFAULT_LAYOUT=pt ;;
	*) export LANG=it_IT.UTF-8 XKB_DEFAULT_LAYOUT=it ;;
esac
# e il fuso orario: senza, l'orologio del pannello e dei programmi segna l'ora di greenwich
export TZ="$(/usr/sbin/resurgo-ora fuso "$L")"
if [ "$(tty)" = /dev/tty1 ] && [ -z "${WAYLAND_DISPLAY:-}" ]; then
	# i programmi di flathub mettono qui i loro .desktop e le icone: il menu li vede anche appena installati
	case :${XDG_DATA_DIRS:-}: in *:/var/lib/flatpak/exports/share:*) ;;
		*) export XDG_DATA_DIRS=${XDG_DATA_DIRS:-/usr/local/share:/usr/share}:/var/lib/flatpak/exports/share ;; esac
	# il menu del tasto destro sul desktop nella stessa lingua: labwc lo cerca prima nella casa. si rifa' solo se
	# e' nostro (resurgo-lingua nella seconda riga)
	M=$HOME/.config/labwc/menu.xml
	if [ -z "${DBUS_SESSION_BUS_ADDRESS:-}" ] && { [ ! -e "$M" ] || sed -n 2p "$M" | grep -q resurgo-lingua; }; then
		mkdir -p "${M%/*}"
		sed -e '2s|.*|<!-- resurgo-lingua: rifatto a ogni accesso da /etc/profile.d/resurgo.sh -->|' \
			-e "s|\"Terminale\"|\"$(resurgo-testo Terminale)\"|" -e "s|\"File\"|\"$(resurgo-testo File)\"|" \
			-e "s|\"Impostazioni\"|\"$(resurgo-testo Impostazioni)\"|" /etc/xdg/labwc/menu.xml > "$M.nuovo" && mv "$M.nuovo" "$M"
	fi
	# il bus della sessione serve al portachiavi delle password (secret service): la shell riparte dentro
	# dbus-run-session, poi ~/.profile accende labwc, e il bus dura quanto lui
	[ -z "${DBUS_SESSION_BUS_ADDRESS:-}" ] && exec dbus-run-session -- /bin/sh -l
fi
unset L M
