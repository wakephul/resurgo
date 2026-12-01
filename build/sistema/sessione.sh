# /etc/profile.d/resurgo.sh: la sessione di tty1 (il desktop). sta nel sistema e non in ~/.profile, che resta
# quello del primo avvio: cosi' arriva anche ai computer gia' installati, con gli aggiornamenti
if [ "$(tty)" = /dev/tty1 ] && [ -z "${WAYLAND_DISPLAY:-}" ]; then
	# i programmi di flathub mettono qui i loro .desktop e le icone: il menu li vede anche appena installati
	case :${XDG_DATA_DIRS:-}: in *:/var/lib/flatpak/exports/share:*) ;;
		*) export XDG_DATA_DIRS=${XDG_DATA_DIRS:-/usr/local/share:/usr/share}:/var/lib/flatpak/exports/share ;; esac
	# il bus della sessione serve al portachiavi delle password (secret service): la shell riparte dentro
	# dbus-run-session, poi ~/.profile accende labwc, e il bus dura quanto lui
	[ -z "${DBUS_SESSION_BUS_ADDRESS:-}" ] && exec dbus-run-session -- /bin/sh -l
fi
